// Smashable chains (SmashableChainIndex, SmashableChain): smashing a chain's targets one after another climbs its
// levels within each level's time limit, and while a level is active the chain's loot replaces the smashed object's.
// The character component keeps the chain, as the client's does.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDCurrencyTableTable.h"
#include "CDSmashableChainTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "Loot.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

TEST(SmashableChainTargets, ReadsEachCommaSeparatedLot) {
	EXPECT_EQ(CDSmashableChain::ParseTargets("1947"), std::vector<LOT>{ 1947 });
	EXPECT_EQ(CDSmashableChain::ParseTargets("1947,1948, 12"), (std::vector<LOT>{ 1947, 1948, 12 }));
	EXPECT_TRUE(CDSmashableChain::ParseTargets("").empty());
	// Empty entries are skipped, a bad one reads as 0 (the client's _wtoi)
	EXPECT_EQ(CDSmashableChain::ParseTargets("5,,x"), (std::vector<LOT>{ 5, 0 }));
}

// A CDClient without the tables has no chains, and loading it is no error
TEST(SmashableChainTable, MissingTablesLoadNoChains) {
	CDClientDatabase::Connect(":memory:");
	CDClientManager::GetEntriesMutable<CDSmashableChainTable>().push_back(CDSmashableChain{});
	EXPECT_NO_THROW(CDSmashableChainTable::Instance().LoadValuesFromDatabase());
	EXPECT_TRUE(CDClientManager::GetTable<CDSmashableChainTable>()->GetChains().empty());
	// Only the index: still none
	CDClientDatabase::ExecuteDML("CREATE TABLE SmashableChainIndex (id INTEGER, targetGroup TEXT, description TEXT, continuous INTEGER);");
	CDClientDatabase::ExecuteDML("INSERT INTO SmashableChainIndex VALUES (1, '1947', 'Test chain', 0);");
	EXPECT_NO_THROW(CDSmashableChainTable::Instance().LoadValuesFromDatabase());
	EXPECT_TRUE(CDClientManager::GetTable<CDSmashableChainTable>()->GetChains().empty());
	CDClientDatabase::Disconnect();
}

class SmashableChainTests : public GameDependenciesTest {
protected:
	static constexpr LOT TARGET = 1947;
	static constexpr LOT OTHER = 4804;
	static constexpr LWOOBJID PLAYER = 0x100000000000000BLL;

	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	CharacterComponent* component{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"Missions (id INTEGER, isMission INTEGER)",
			"LootMatrix (id INTEGER, LootMatrixIndex INTEGER, LootTableIndex INTEGER)",
			"LootTable (id INTEGER, LootMatrixIndex INTEGER, LootTableIndex INTEGER)",
			"SmashableChainIndex (id INTEGER, targetGroup TEXT, description TEXT, continuous INTEGER)",
			"SmashableChain (chainIndex INTEGER, chainLevel INTEGER, lootMatrixID INTEGER, rarityTableIndex INTEGER, currencyIndex INTEGER, currencyLevel INTEGER, smashCount INTEGER, timeLimit INTEGER, chainStepID INTEGER)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		// The CDClient's test chain
		CDClientDatabase::ExecuteDML("INSERT INTO SmashableChainIndex VALUES (1, '1947', 'Test chain', 0);");
		CDClientDatabase::ExecuteDML("INSERT INTO SmashableChain VALUES (1, 1, 48, 4, 1, 1, 4, 30, 1), (1, 2, 47, 4, 1, 1, 5, 30, 2), (1, 3, 46, 4, 1, 1, 6, 30, 3), (1, 4, 45, 4, 1, 1, 7, 30, 4);");
		CDSmashableChainTable::Instance().LoadValuesFromDatabase();

		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		for (const LOT lot : { 1, TARGET, OTHER }) registry.insert_or_assign(static_cast<uint64_t>(lot), 0);
		registry.insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		Game::entityManager->CreateEntity(info, nullptr, nullptr, true, 0x3FFFFFFFFFFELL); // the zone control

		info.lot = 1;
		character = std::make_unique<Character>(1, nullptr);
		player = std::make_unique<Entity>(PLAYER, info);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		component = player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		component->InitializeStatisticsFromString("");
		Game::entityManager->_addEntity(player.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		CDClientManager::GetEntriesMutable<CDSmashableChainTable>().clear();
		CDClientManager::GetEntriesMutable<CDCurrencyTableTable>().clear();
		TearDownDependencies();
	}

	void Smashed(const LOT lot) {
		GameMessages::SmashedObject msg;
		msg.target = PLAYER;
		msg.templateID = lot;
		msg.objectID = 0x2000;
		player->HandleMsg(msg);
	}

	std::optional<GameMessages::CheckSmashchainOverride> Override() {
		GameMessages::CheckSmashchainOverride msg;
		msg.target = PLAYER;
		if (!player->HandleMsg(msg)) return std::nullopt;
		return msg;
	}
};

TEST_F(SmashableChainTests, LoadsTheChainAndItsLevels) {
	const auto& chains = CDClientManager::GetTable<CDSmashableChainTable>()->GetChains();
	ASSERT_EQ(chains.size(), 1u);
	const auto& chain = chains[0];
	EXPECT_EQ(chain.id, 1);
	EXPECT_FALSE(chain.continuous);
	EXPECT_EQ(chain.targets, std::vector<LOT>{ TARGET });
	EXPECT_EQ(chain.levels[0].lootMatrixID, 48);
	EXPECT_EQ(chain.levels[0].smashCount, 4);
	EXPECT_EQ(chain.levels[3].lootMatrixID, 45);
	EXPECT_EQ(chain.levels[3].smashCount, 7);
	EXPECT_EQ(chain.levels[3].timeLimit, 30);
	EXPECT_EQ(chain.levels[2].rarityTableIndex, 4);
	EXPECT_EQ(chain.levels[2].currencyIndex, 1);
	EXPECT_EQ(chain.levels[2].currencyLevel, 1);
}

TEST_F(SmashableChainTests, NoChainWithoutATargetSmash) {
	EXPECT_FALSE(Override().has_value());
	Smashed(OTHER);
	EXPECT_EQ(component->GetSmashChainID(), 0);
	EXPECT_FALSE(Override().has_value());
}

// The first target smash starts the chain at level 1 and counts as its first smash; the level's loot replaces the
// object's from then on
TEST_F(SmashableChainTests, ATargetSmashStartsTheChain) {
	Smashed(TARGET);
	EXPECT_EQ(component->GetSmashChainID(), 1);
	EXPECT_EQ(component->GetSmashChainLevel(), 0);
	EXPECT_FLOAT_EQ(component->GetSmashChainProgress(), 0.25f);
	const auto loot = Override();
	ASSERT_TRUE(loot.has_value());
	EXPECT_EQ(loot->lootMatrixID, 48);
	EXPECT_EQ(loot->rarityTableIndex, 4);
	EXPECT_EQ(loot->currencyIndex, 1);
	EXPECT_EQ(loot->currencyLevel, 1);
}

// Each level takes its smashCount smashes, then the next starts with its own loot
TEST_F(SmashableChainTests, FullLevelsClimbTheChain) {
	for (int i = 0; i < 4; i++) Smashed(TARGET);
	EXPECT_EQ(component->GetSmashChainLevel(), 1);
	EXPECT_FLOAT_EQ(component->GetSmashChainProgress(), 0.0f);
	EXPECT_EQ(Override()->lootMatrixID, 47);
	for (int i = 0; i < 5; i++) Smashed(TARGET);
	EXPECT_EQ(component->GetSmashChainLevel(), 2);
	EXPECT_EQ(Override()->lootMatrixID, 46);
	for (int i = 0; i < 6; i++) Smashed(TARGET);
	EXPECT_EQ(component->GetSmashChainLevel(), 3);
	EXPECT_EQ(Override()->lootMatrixID, 45);
	// The last level full: a chain that is not continuous ends
	for (int i = 0; i < 6; i++) Smashed(TARGET);
	EXPECT_EQ(component->GetSmashChainLevel(), 3);
	Smashed(TARGET);
	EXPECT_EQ(component->GetSmashChainID(), 0);
	EXPECT_FALSE(Override().has_value());
}

// A continuous chain stays at its last level
TEST_F(SmashableChainTests, AContinuousChainStaysAtItsLastLevel) {
	CDClientManager::GetEntriesMutable<CDSmashableChainTable>()[0].continuous = true;
	for (int i = 0; i < 4 + 5 + 6 + 7 + 3; i++) Smashed(TARGET);
	EXPECT_EQ(component->GetSmashChainID(), 1);
	EXPECT_EQ(component->GetSmashChainLevel(), 3);
	EXPECT_EQ(Override()->lootMatrixID, 45);
}

// Smashing anything else ends the chain
TEST_F(SmashableChainTests, AnotherSmashEndsTheChain) {
	for (int i = 0; i < 5; i++) Smashed(TARGET);
	ASSERT_EQ(component->GetSmashChainLevel(), 1);
	Smashed(OTHER);
	EXPECT_EQ(component->GetSmashChainID(), 0);
	EXPECT_EQ(component->GetSmashChainLevel(), 0);
	// A new target smash starts over at level 1
	Smashed(TARGET);
	EXPECT_EQ(component->GetSmashChainLevel(), 0);
	EXPECT_FLOAT_EQ(component->GetSmashChainProgress(), 0.25f);
}

// A level that runs past its time limit ends the chain; a new level starts its own time
TEST_F(SmashableChainTests, ALevelEndsAfterItsTimeLimit) {
	Smashed(TARGET);
	component->Run(29.0f);
	EXPECT_EQ(component->GetSmashChainID(), 1);
	for (int i = 0; i < 3; i++) Smashed(TARGET); // level 2 starts: its 30 seconds start now
	ASSERT_EQ(component->GetSmashChainLevel(), 1);
	component->Run(29.5f);
	EXPECT_EQ(component->GetSmashChainID(), 1);
	component->Run(0.5f);
	EXPECT_EQ(component->GetSmashChainID(), 0);
	EXPECT_FALSE(Override().has_value());
}

TEST_F(SmashableChainTests, NoTimeLimitKeepsTheChain) {
	CDClientManager::GetEntriesMutable<CDSmashableChainTable>()[0].levels[0].timeLimit = 0;
	Smashed(TARGET);
	component->Run(10000.0f);
	EXPECT_EQ(component->GetSmashChainID(), 1);
}

// Smashing an object tells its killer (the killer's chain climbs); a silent kill does not
TEST_F(SmashableChainTests, ASmashTellsTheKiller) {
	EntityInfo crateInfo{};
	crateInfo.lot = TARGET;
	auto* const crate = Game::entityManager->CreateEntity(crateInfo);
	ASSERT_NE(crate, nullptr);
	auto* const destroyable = crate->AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxHealth(1.0f);
	destroyable->SetHealth(1);
	destroyable->SetIsSmashable(true);
	destroyable->Smash(PLAYER);
	EXPECT_EQ(component->GetSmashChainID(), 1);
	EXPECT_FLOAT_EQ(component->GetSmashChainProgress(), 0.25f);

	auto* const silent = Game::entityManager->CreateEntity(crateInfo);
	auto* const silentDestroyable = silent->AddComponent<DestroyableComponent>(-1);
	silentDestroyable->SetMaxHealth(1.0f);
	silentDestroyable->SetHealth(1);
	silentDestroyable->Smash(PLAYER, eKillType::SILENT);
	EXPECT_FLOAT_EQ(component->GetSmashChainProgress(), 0.25f);
}

// The chain level's coins come from its currency index at its currency level
TEST_F(SmashableChainTests, TheLevelsCoinsComeFromItsCurrencyIndexAndLevel) {
	auto& currency = CDClientManager::GetEntriesMutable<CDCurrencyTableTable>();
	currency.push_back(CDCurrencyTable{ 1, 1, 3, 5, 1 });
	currency.push_back(CDCurrencyTable{ 1, 2, 5, 9, 2 });
	EXPECT_EQ(Loot::GetCurrencyRange(1, 1), (std::pair<uint32_t, uint32_t>{ 3, 5 }));
	EXPECT_EQ(Loot::GetCurrencyRange(1, 2), (std::pair<uint32_t, uint32_t>{ 5, 9 }));
	EXPECT_EQ(Loot::GetCurrencyRange(1, 3), (std::pair<uint32_t, uint32_t>{ 0, 0 }));
	EXPECT_EQ(Loot::GetCurrencyRange(7, 1), (std::pair<uint32_t, uint32_t>{ 0, 0 }));
}

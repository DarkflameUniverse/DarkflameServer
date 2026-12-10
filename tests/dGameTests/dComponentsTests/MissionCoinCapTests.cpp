// A mission is not turned in when its coin reward would take the character's coins past the most it can hold (the
// save's cm), as the 1.10.64 client checks before it sends the turn in (LWOMissionComponent::CheckCanReceiveAllRewards).
// The first completion pays the first reward, a repeat the repeat reward; a refused turn in changes nothing.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "CDMissionNPCComponentTable.h"
#include "CDMissionsTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "InventoryComponent.h"
#include "LevelProgressionComponent.h"
#include "Mission.h"
#include "MissionComponent.h"
#include "MissionMessages.h"
#include "MissionOfferComponent.h"
#include "WorldConfig.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "dZoneManager.h"
#include "eItemType.h"
#include "eMissionState.h"
#include "eReplicaComponentType.h"

#include "tinyxml2.h"

#include <gtest/gtest.h>
#include <string>

class MissionCoinCapTests : public GameDependenciesTest {
protected:
	static constexpr LOT HAT = 8200;
	static constexpr int32_t GIVER = 99200;
	static constexpr uint32_t MISSION = 992001;  // 100 coins, repeat 40 coins
	static constexpr uint32_t WALLET = 992002;   // 100 coins and 50 more room
	static constexpr uint32_t REPEATED = 992003; // 100 coins, repeat 0
	static constexpr LWOOBJID PLAYER = 0x1000000000000051LL;
	static constexpr LWOOBJID NPC = 0x1000000000000052LL;

	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> npc;
	CharacterComponent* characterComponent{};
	InventoryComponent* inventory{};
	MissionComponent* missions{};
	// What the player held when the mission was made ready
	int64_t uscore{};
	int64_t reputation{};
	uint32_t hats{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:"); // MissionComponent counts the achievements
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);"); // the unused reward slots
		WorldConfig config;
		config.levelCap = 45;
		Game::zoneManager->_setWorldConfig(config);

		const auto componentID = static_cast<uint32_t>(97000 + HAT);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(HAT), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(HAT), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.itemType = static_cast<uint32_t>(eItemType::HAT);
		component.stackSize = 1;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);

		auto& rows = CDClientManager::GetEntriesMutable<CDMissionsTable>();
		rows.push_back(Row(MISSION, 100, 40));
		rows.push_back(Row(WALLET, 100, 40));
		rows.back().reward_maxwallet = 50;
		rows.push_back(Row(REPEATED, 100, 0));
		CDClientManager::GetEntriesMutable<CDMissionNPCComponentTable>() = { { GIVER, MISSION, false, true, "" }, { GIVER, WALLET, false, true, "" }, { GIVER, REPEATED, false, true, "" } };

		info.lot = 1;
		character = std::make_unique<Character>(1, nullptr);
		player = std::make_unique<Entity>(PLAYER, info);
		// The inventory loads its save from the character, which has none here: it is made before the character is set
		inventory = player->AddComponent<InventoryComponent>(-1);
		player->SetCharacter(character.get());
		characterComponent = player->AddComponent<CharacterComponent>(-1, character.get(), GameMessageTestUtils::ClientAddress());
		player->AddComponent<LevelProgressionComponent>(-1);
		missions = player->AddComponent<MissionComponent>(-1);
		Game::entityManager->_addEntity(player.get());
		info.lot = 0;
		npc = std::make_unique<Entity>(NPC, info);
		npc->AddComponent<MissionOfferComponent>(GIVER)->LoadDataFromTemplate();
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		npc.reset();
		player.reset();
		character.reset();
		CDClientManager::GetEntriesMutable<CDMissionsTable>().clear();
		CDClientManager::GetEntriesMutable<CDMissionNPCComponentTable>().clear();
		TearDownDependencies();
	}

	static CDMissions Row(const uint32_t id, const int64_t coins, const int64_t repeatCoins) {
		CDMissions row{};
		row.id = id;
		row.isMission = true;
		row.repeatable = true;
		row.cooldownTime = -1;
		row.offer_objectID = -1;
		row.target_objectID = -1;
		for (auto* const item : { &row.reward_item1, &row.reward_item2, &row.reward_item3, &row.reward_item4,
			&row.reward_item1_repeatable, &row.reward_item2_repeatable, &row.reward_item3_repeatable, &row.reward_item4_repeatable }) *item = LOT_NULL;
		row.reward_item1_count = row.reward_item2_count = row.reward_item3_count = row.reward_item4_count = -1;
		row.reward_item1_repeat_count = row.reward_item2_repeat_count = row.reward_item3_repeat_count = row.reward_item4_repeat_count = -1;
		row.reward_item1 = HAT;
		row.reward_item1_count = 1;
		row.reward_item1_repeatable = HAT;
		row.reward_item1_repeat_count = 1;
		row.reward_currency = coins;
		row.reward_currency_repeatable = repeatCoins;
		row.LegoScore = 25;
		row.reward_reputation = 7;
		return row;
	}

	// The player with `coins` of at most `most`, and the mission ready to turn in (a repeat when `repeat`)
	void Ready(const uint32_t id, const int64_t coins, const int64_t most, const bool repeat = false) {
		tinyxml2::XMLDocument doc;
		const auto save = "<obj v=\"1\"><char cc=\"" + std::to_string(coins) + "\" cm=\"" + std::to_string(most) + "\" gm=\"0\"/></obj>";
		ASSERT_EQ(doc.Parse(save.c_str()), tinyxml2::XML_SUCCESS);
		characterComponent->LoadFromSaveData(doc);
		missions->RemoveMission(id);
		uscore = characterComponent->GetUScore();
		reputation = characterComponent->GetReputation();
		hats = inventory->GetLotCount(HAT);
		const auto ids = std::to_string(id);
		const auto done = repeat ? "<m id=\"" + ids + "\" state=\"8\" cct=\"1\" cts=\"1000\"/>" : std::string();
		const auto xml = "<obj v=\"1\"><mis><done>" + done + "</done><cur><m id=\"" + ids + "\" state=\"" + (repeat ? "12" : "4") + "\"/></cur></mis></obj>";
		doc.Parse(xml.c_str());
		missions->LoadFromSaveData(doc);
	}

	void TurnIn(const uint32_t id, const bool repeat = false) {
		GameMessages::MissionDialogueOK ok;
		ok.target = NPC;
		ok.iMissionState = repeat ? eMissionState::COMPLETE_READY_TO_COMPLETE : eMissionState::READY_TO_COMPLETE;
		ok.missionID = id;
		ok.responder = PLAYER;
		GameMessages::NetGameMsgEvent<GameMessages::MissionDialogueOK> event(ok);
		event.sysAddr = GameMessageTestUtils::ClientAddress();
		event.sender = player.get();
		EXPECT_TRUE(npc->HandleMsg(event));
	}

	void ExpectNothingGranted(const uint32_t id, const int64_t coins, const eMissionState state) {
		EXPECT_EQ(characterComponent->GetCoins(), coins);
		EXPECT_EQ(characterComponent->GetUScore(), uscore);
		EXPECT_EQ(characterComponent->GetReputation(), reputation);
		EXPECT_EQ(inventory->GetLotCount(HAT), hats);
		EXPECT_EQ(missions->GetMission(id)->GetMissionState(), state);
	}
};

TEST_F(MissionCoinCapTests, ExactlyAtTheMostIsTurnedIn) {
	Ready(MISSION, 400, 500);
	TurnIn(MISSION);
	EXPECT_EQ(characterComponent->GetCoins(), 500);
	EXPECT_EQ(missions->GetMission(MISSION)->GetMissionState(), eMissionState::COMPLETE);
	EXPECT_EQ(inventory->GetLotCount(HAT), 1u);
	EXPECT_EQ(characterComponent->GetUScore(), 25);
}

TEST_F(MissionCoinCapTests, OneCoinOverIsRefusedAndNothingIsGranted) {
	Ready(MISSION, 401, 500);
	TurnIn(MISSION);
	ExpectNothingGranted(MISSION, 401, eMissionState::READY_TO_COMPLETE);
	EXPECT_EQ(missions->GetMission(MISSION)->GetCompletions(), 0u);
	// Room made, the same turn in goes through
	characterComponent->SetCoins(400, eLootSourceType::NONE);
	TurnIn(MISSION);
	EXPECT_EQ(characterComponent->GetCoins(), 500);
	EXPECT_EQ(missions->GetMission(MISSION)->GetMissionState(), eMissionState::COMPLETE);
}

TEST_F(MissionCoinCapTests, AFullWalletRefusesTheTurnIn) {
	Ready(MISSION, 500, 500);
	TurnIn(MISSION);
	ExpectNothingGranted(MISSION, 500, eMissionState::READY_TO_COMPLETE);
}

TEST_F(MissionCoinCapTests, RepeatsPayTheRepeatReward) {
	// The repeat reward is 40: 460 fits, 461 does not, though the first reward (100) would not fit either
	Ready(MISSION, 460, 500, true);
	TurnIn(MISSION, true);
	EXPECT_EQ(characterComponent->GetCoins(), 500);
	EXPECT_EQ(missions->GetMission(MISSION)->GetMissionState(), eMissionState::COMPLETE);

	Ready(MISSION, 461, 500, true);
	TurnIn(MISSION, true);
	ExpectNothingGranted(MISSION, 461, eMissionState::COMPLETE_READY_TO_COMPLETE);

	// A repeat with no coin reward is never refused for coins, whatever the wallet holds
	Ready(REPEATED, 500, 500, true);
	TurnIn(REPEATED, true);
	EXPECT_EQ(characterComponent->GetCoins(), 500);
	EXPECT_EQ(missions->GetMission(REPEATED)->GetMissionState(), eMissionState::COMPLETE);
}

TEST_F(MissionCoinCapTests, TheMaxWalletRewardRaisesTheLimit) {
	// 450 and the 100 coin reward is 550, the most (500) and the 50 more: turned in (the coins stop at the most)
	Ready(WALLET, 450, 500);
	TurnIn(WALLET);
	EXPECT_EQ(characterComponent->GetCoins(), 500);
	EXPECT_EQ(missions->GetMission(WALLET)->GetMissionState(), eMissionState::COMPLETE);

	Ready(WALLET, 451, 500);
	TurnIn(WALLET);
	ExpectNothingGranted(WALLET, 451, eMissionState::READY_TO_COMPLETE);
}

TEST_F(MissionCoinCapTests, FarBelowTheMostIsUnaffected) {
	Ready(MISSION, 1000, INT64_MAX);
	TurnIn(MISSION);
	EXPECT_EQ(characterComponent->GetCoins(), 1100);
	EXPECT_EQ(missions->GetMission(MISSION)->GetMissionState(), eMissionState::COMPLETE);
	// Next to the largest int64 the sum is not allowed to wrap around
	Ready(MISSION, INT64_MAX - 99, INT64_MAX);
	TurnIn(MISSION);
	EXPECT_EQ(characterComponent->GetCoins(), INT64_MAX - 99);
	Ready(MISSION, INT64_MAX - 100, INT64_MAX);
	TurnIn(MISSION);
	EXPECT_EQ(characterComponent->GetCoins(), INT64_MAX);
}

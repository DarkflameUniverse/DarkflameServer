// The choice build: its ChoiceBuildComponent row and what a player using it does
#include "GameDependencies.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

#include "ActivityMessages.h"
#include "BitStream.h"
#include "CDChoiceBuildComponentTable.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDRebuildComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ChoiceBuildComponent.h"
#include "DestroyableComponent.h"
#include "EntityManager.h"
#include "ObjectMessages.h"
#include "ScriptMessages.h"
#include "Entity.h"
#include "QuickBuildComponent.h"
#include "eQuickBuildState.h"

#include <gtest/gtest.h>
#include <memory>
#include <vector>

using namespace GameMessageTestUtils;

namespace {
	constexpr LOT PICK_LOT = 7003;
	constexpr int32_t PICK_QUICKBUILD = 102;

	// The pick is made through the entity manager, which reads the CDClient: an empty one, with the pick's registry rows
	void ConnectChoiceCDClient() {
		if (!CDClientDatabase::isConnected) {
			CDClientDatabase::Connect(":memory:");
			for (const auto* table : {
				"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
				"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
				"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
				"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
				"ItemSets (setID INTEGER, itemIDs TEXT)",
				"Factions (faction INTEGER, enemyList TEXT)",
				}) {
				CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
			}
		}
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(PICK_LOT), 0);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::QUICK_BUILD) << 32 | static_cast<uint64_t>(PICK_LOT), PICK_QUICKBUILD);
		auto& rebuilds = CDClientManager::GetEntriesMutable<CDRebuildComponentTable>();
		rebuilds.clear();
		CDRebuildComponent rebuild{};
		rebuild.id = PICK_QUICKBUILD;
		rebuild.reset_time = 60.0f;
		rebuild.complete_time = 0.0f;
		rebuild.take_imagination = 0;
		rebuild.time_before_smash = 10.0f;
		rebuilds.push_back(rebuild);
		auto& choiceBuilds = CDClientManager::GetEntriesMutable<CDChoiceBuildComponentTable>();
		choiceBuilds.clear();
		choiceBuilds.push_back(CDChoiceBuildComponent{ 4, { 7005, PICK_LOT, 7004 }, 2 });
	}
}


// The selections are LOTs split on ',' ';' or ':', in order; the stock rows write them with and without spaces
TEST(ChoiceBuildSelections, ParsesTheStockRows) {
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("5846,5847,5848,5845"), (std::vector<LOT>{ 5846, 5847, 5848, 5845 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("6412, 6413, 8568"), (std::vector<LOT>{ 6412, 6413, 8568 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("1;2:3"), (std::vector<LOT>{ 1, 2, 3 }));
	EXPECT_TRUE(CDChoiceBuildComponentTable::ParseSelections("").empty());
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("7003,,x,7004"), (std::vector<LOT>{ 7003, 7004 }));
}

class ChoiceBuildComponentTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		ConnectChoiceCDClient();
	}
	void TearDown() override { TearDownDependencies(); }

	// A quickbuild's construction: no destroyable (three empty bits), the builder block (nobody), then the state block
	// up to the choice build flag (a plain quickbuild has its activator); then, for a pick, its reset time; then the
	// activator position and reposition flag
	static void QuickBuildConstruction(RakNet::BitStream& expected, const bool isChoiceBuild, const float resetTime) {
		expected.Write(false);
		expected.Write(false);
		expected.Write(false);
		expected.Write(true);
		expected.Write<uint32_t>(0);
		expected.Write(true);
		expected.Write(eQuickBuildState::OPEN);
		expected.Write(false); // reset effect
		expected.Write(!isChoiceBuild); // activator
		expected.Write(0.0f);
		expected.Write(0.0f);
		expected.Write(isChoiceBuild);
		if (isChoiceBuild) expected.Write(resetTime);
		expected.Write(NiPoint3Constant::ZERO);
		expected.Write(true); // reposition the player
	}

	static std::vector<uint8_t> Bytes(RakNet::BitStream& stream) {
		return { stream.GetData(), stream.GetData() + stream.GetNumberOfBytesUsed() };
	}
};

// A pick (is_ChoiceBuild) carries its reset time right after the flag; any other quickbuild only the false flag
TEST_F(ChoiceBuildComponentTests, PickQuickBuildCarriesItsResetTime) {
	for (const bool isChoiceBuild : { false, true }) {
		Entity entity(0x0000400000000010LL, info);
		if (isChoiceBuild) entity.SetVar<bool>(u"is_ChoiceBuild", true);
		auto* const quickBuild = entity.AddComponent<QuickBuildComponent>(-1);
		quickBuild->SetResetTime(60.0f);
		// Adding it reads the level config: the pick has the flag and no activator, the plain one spawned its activator
		EXPECT_EQ(quickBuild->IsChoiceBuild(), isChoiceBuild);
		EXPECT_EQ(quickBuild->GetActivator() == nullptr, isChoiceBuild);

		RakNet::BitStream stream;
		quickBuild->Serialize(stream, true);
		RakNet::BitStream expected;
		QuickBuildConstruction(expected, isChoiceBuild, 60.0f);
		EXPECT_EQ(stream.GetNumberOfBitsUsed(), expected.GetNumberOfBitsUsed());
		EXPECT_EQ(Bytes(stream), Bytes(expected));
	}
}

// Use, pick, build and back: the whole of a choice build's turn
class ChoiceBuildFlowTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		ConnectChoiceCDClient();
		auto playerInfo = info;
		playerInfo.lot = 1;
		player = std::make_unique<Entity>(0x1000000000000001LL, playerInfo);
		Game::entityManager->_addEntity(player.get());
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		destroyable = player->AddComponent<DestroyableComponent>(-1);
		destroyable->SetMaxImagination(10);
		destroyable->SetImagination(10);

		auto choiceInfo = info;
		choiceInfo.lot = 7002;
		choiceInfo.pos = NiPoint3(10.0f, 20.0f, 30.0f);
		choiceBuildEntity = std::make_unique<Entity>(0x0000400000000100LL, choiceInfo);
		Game::entityManager->_addEntity(choiceBuildEntity.get());
		choiceBuild = choiceBuildEntity->AddComponent<ChoiceBuildComponent>(4);
		choiceBuild->LoadDataFromTemplate();
		choiceBuild->LoadConfigData();
	}

	void TearDown() override {
		if (auto* const pick = Game::entityManager->GetEntity(choiceBuild->GetChildObject())) {
			Game::entityManager->DestroyEntity(pick);
			Game::entityManager->UpdateEntities(0.0f);
		}
		choiceBuild = nullptr;
		Game::entityManager->_removeEntity(choiceBuildEntity->GetObjectID());
		choiceBuildEntity.reset();
		Game::entityManager->_removeEntity(player->GetObjectID());
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		TearDownDependencies();
	}

	std::vector<CapturedPacket> Use() {
		return Capture([&] {
			GameMessages::RequestUseEvent use(GameMessages::RequestUse{}, *player);
			choiceBuildEntity->HandleMsg(use);
			});
	}

	bool Confirm(const uint32_t index, const LWOOBJID user) {
		GameMessages::ChoiceBuildSelectionConfirmed confirmed;
		confirmed.target = choiceBuildEntity->GetObjectID();
		confirmed.index = index;
		confirmed.user = user;
		GameMessages::NetGameMsgEvent<GameMessages::ChoiceBuildSelectionConfirmed> event(confirmed);
		return choiceBuild->MsgChoiceBuildSelectionConfirmed(event);
	}

	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	DestroyableComponent* destroyable{};
	std::unique_ptr<Entity> choiceBuildEntity;
	ChoiceBuildComponent* choiceBuild{};
};

TEST_F(ChoiceBuildFlowTests, ReadsItsRowAndTheLevelOverride) {
	EXPECT_EQ(choiceBuild->GetSelections(), (std::vector<LOT>{ 7005, PICK_LOT, 7004 }));
	EXPECT_EQ(choiceBuild->GetImaginationOverride(), 2);
	choiceBuildEntity->SetVar<int32_t>(u"imaginationoverride", -1);
	choiceBuild->LoadConfigData();
	EXPECT_EQ(choiceBuild->GetImaginationOverride(), -1);
}

// Using it: the user goes into the choice build, then the user's window opens (EnableActivity, to that client only)
TEST_F(ChoiceBuildFlowTests, UseOpensTheWindow) {
	const auto sent = Use();
	EXPECT_EQ(choiceBuild->GetUserID(), player->GetObjectID());
	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::Waiting);
	const auto enables = SentGameMessages<GameMessages::EnableActivity>(sent);
	ASSERT_EQ(enables.size(), 1u);
	EXPECT_TRUE(enables[0].bEnable);
	EXPECT_FALSE(enables[0].bFail);
	EXPECT_EQ(enables[0].target, choiceBuildEntity->GetObjectID());
}

// Without the override's imagination nothing happens
TEST_F(ChoiceBuildFlowTests, UseNeedsTheOverridesImagination) {
	destroyable->SetImagination(1);
	const auto sent = Use();
	EXPECT_EQ(choiceBuild->GetUserID(), LWOOBJID_EMPTY);
	EXPECT_TRUE(SentGameMessages<GameMessages::EnableActivity>(sent).empty());

	destroyable->SetImagination(2);
	Use();
	EXPECT_EQ(choiceBuild->GetUserID(), player->GetObjectID());
}

// Closing the window lets the user go
TEST_F(ChoiceBuildFlowTests, CancelClearsTheUser) {
	Use();
	GameMessages::RequestActivityExit exit;
	exit.target = choiceBuildEntity->GetObjectID();
	exit.userID = player->GetObjectID();
	GameMessages::NetGameMsgEvent<GameMessages::RequestActivityExit> event(exit);
	EXPECT_TRUE(choiceBuild->MsgRequestActivityExit(event));
	EXPECT_EQ(choiceBuild->GetUserID(), LWOOBJID_EMPTY);
	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::Waiting);
}

// A pick out of range, or by someone who isn't the user, does nothing
TEST_F(ChoiceBuildFlowTests, ConfirmIsOnlyTheUsersAndInRange) {
	EXPECT_FALSE(Confirm(1, player->GetObjectID())); // nobody used it
	Use();
	EXPECT_FALSE(Confirm(3, player->GetObjectID()));
	EXPECT_FALSE(Confirm(1, 0x1000000000000099LL));
	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::Waiting);
	EXPECT_EQ(choiceBuild->GetChildObject(), LWOOBJID_EMPTY);
}

// The pick: spawned as the choice build's child where it stands, with is_ChoiceBuild; building for the user at once;
// when built the scripts hear ChoicebuildComplete; when it is gone the choice build waits again
TEST_F(ChoiceBuildFlowTests, PickIsBuiltThenTheChoiceBuildWaitsAgain) {
	uint32_t heardIndex = 99;
	LWOOBJID heardUser = LWOOBJID_EMPTY;
	int32_t heard = 0;
	choiceBuildEntity->RegisterMsg(MessageType::Game::CHOICEBUILD_COMPLETE, [&](GameMessages::GameMsg& msg) {
		const auto& complete = static_cast<GameMessages::ChoicebuildComplete&>(msg);
		heardIndex = complete.index;
		heardUser = complete.user;
		heard++;
		return true;
		});

	Use();
	ASSERT_TRUE(Confirm(1, player->GetObjectID()));

	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::Building);
	EXPECT_EQ(choiceBuild->GetUserID(), player->GetObjectID());
	auto* const pick = Game::entityManager->GetEntity(choiceBuild->GetChildObject());
	ASSERT_NE(pick, nullptr);
	EXPECT_EQ(pick->GetLOT(), PICK_LOT);
	EXPECT_EQ(pick->GetParentEntity(), choiceBuildEntity.get());
	EXPECT_EQ(pick->GetPosition(), choiceBuildEntity->GetPosition());
	EXPECT_TRUE(pick->GetVar<bool>(u"is_ChoiceBuild"));
	auto* const quickBuild = pick->GetComponent<QuickBuildComponent>();
	ASSERT_NE(quickBuild, nullptr);
	EXPECT_TRUE(quickBuild->IsChoiceBuild());
	EXPECT_EQ(quickBuild->GetState(), eQuickBuildState::BUILDING);
	EXPECT_EQ(quickBuild->GetBuilder(), player.get());
	EXPECT_EQ(quickBuild->GetActivator(), nullptr);

	// A second pick while one is out does nothing
	EXPECT_FALSE(Confirm(0, player->GetObjectID()));

	// The construction the clients get: the state, the pick and the user
	RakNet::BitStream update;
	choiceBuild->Serialize(update, false);
	RakNet::BitStream expected;
	expected.Write1();
	expected.Write<uint32_t>(1);
	expected.Write(pick->GetObjectID());
	expected.Write(player->GetObjectID());
	EXPECT_EQ(update.GetNumberOfBitsUsed(), expected.GetNumberOfBitsUsed());
	EXPECT_EQ(std::vector<uint8_t>(update.GetData(), update.GetData() + update.GetNumberOfBytesUsed()),
		std::vector<uint8_t>(expected.GetData(), expected.GetData() + expected.GetNumberOfBytesUsed()));

	for (int i = 0; i < 3 && quickBuild->GetState() != eQuickBuildState::COMPLETED; i++) quickBuild->Run(0.1f);
	ASSERT_EQ(quickBuild->GetState(), eQuickBuildState::COMPLETED);
	EXPECT_EQ(heard, 1);
	EXPECT_EQ(heardIndex, 1u);
	EXPECT_EQ(heardUser, player->GetObjectID());
	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::Building);

	// The pick goes (its reset, a smash): the choice build waits again, with no pick and no user
	Game::entityManager->DestroyEntity(pick);
	Game::entityManager->UpdateEntities(0.0f);
	EXPECT_EQ(Game::entityManager->GetEntity(choiceBuild->GetChildObject()), nullptr);
	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::Waiting);
	EXPECT_EQ(choiceBuild->GetChildObject(), LWOOBJID_EMPTY);
	EXPECT_EQ(choiceBuild->GetUserID(), LWOOBJID_EMPTY);

	// And it can be used again
	Use();
	EXPECT_EQ(choiceBuild->GetUserID(), player->GetObjectID());
}

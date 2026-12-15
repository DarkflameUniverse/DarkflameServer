#include "GameDependencies.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

#include "Character.h"
#include "CharacterComponent.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDRebuildComponentTable.h"
#include "Entity.h"
#include "FlagComponent.h"
#include "PlayerMessages.h"
#include "dZoneManager.h"
#include "ObjectMessages.h"
#include "QuickBuildComponent.h"
#include "QuickBuildMessages.h"
#include "ReplicaLiveBits.h"
#include "ScriptMessages.h"
#include "TriggerComponent.h"
#include "ZoneMessages.h"
#include "eQuickBuildState.h"

#include <algorithm>
#include <memory>

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

namespace {
	// The quick build spawns its activator through the entity manager, which reads the CDClient: give it an empty one.
	void ConnectEmptyCDClient() {
		if (CDClientDatabase::isConnected) return;
		CDClientDatabase::Connect(":memory:");
		for (const auto* table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
			"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
			"ItemSets (setID INTEGER, itemIDs TEXT)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE ") + table + ";");
		}
	}
}

// What a finished quickbuild sends, compared with live (744 successful builds in the live captures).
class QuickBuildCompleteTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		ConnectEmptyCDClient();
		Game::zoneManager->LoadZone(LWOZONEID(1101, 0, 0)); // the zone of the live samples below
		auto playerInfo = info;
		playerInfo.lot = 1;
		player = std::make_unique<Entity>(0x1000000000000001LL, playerInfo);
		Game::entityManager->_addEntity(player.get()); // the quickbuild looks its builder up there
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());

		auto buildInfo = info;
		buildInfo.lot = 4717;
		build = std::make_unique<Entity>(0x0102030405060708LL, buildInfo);
		quickBuild = build->AddComponent<QuickBuildComponent>(-1);
		quickBuild->SetResetTime(20.0f);
		quickBuild->SetCompleteTime(0.0f);
	}

	// Starts the build and runs updates until it completes (the first update only sets up the imagination drain).
	std::vector<CapturedPacket> Build() {
		{ GameMessages::RequestUseEvent use(GameMessages::RequestUse{}, *player); quickBuild->OnRequestUse(use); }
		return Capture([&] {
			for (int i = 0; i < 3 && quickBuild->GetState() != eQuickBuildState::COMPLETED; i++) quickBuild->Run(0.1f);
			});
	}

	void TearDown() override {
		quickBuild = nullptr;
		build.reset();
		Game::entityManager->_removeEntity(player->GetObjectID());
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		TearDownDependencies();
	}

	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> build;
	QuickBuildComponent* quickBuild{};
};

TEST_F(QuickBuildCompleteTests, SuccessHasNoDuration) {
	const auto sent = Build();
	ASSERT_EQ(quickBuild->GetState(), eQuickBuildState::COMPLETED);
	const auto enables = SentGameMessages<GameMessages::EnableRebuild>(sent);
	ASSERT_EQ(enables.size(), 1u);
	EXPECT_TRUE(enables[0].bSuccess);
	EXPECT_FALSE(enables[0].bFail);
	EXPECT_EQ(enables[0].fDuration, 0.0f);
	EXPECT_EQ(enables[0].user, player->GetObjectID());
}

// Live sends the builder one more QuickBuildsCompleted for this zone after the EnableRebuild. Bytes: a live
// ModifyPlayerZoneStatistic from zone 1101 with the player ID replaced.
TEST_F(QuickBuildCompleteTests, ZoneStatisticFollowsEnableRebuild) {
	const auto sent = Build();
	const auto ids = SentGameMessageIds(sent);
	const auto enable = std::find(ids.begin(), ids.end(), MessageType::Game::ENABLE_REBUILD);
	const auto statistic = std::find(ids.begin(), ids.end(), MessageType::Game::MODIFY_PLAYER_ZONE_STATISTIC);
	ASSERT_NE(statistic, ids.end());
	EXPECT_LT(enable, statistic);

	std::vector<CapturedPacket> statistics;
	for (const auto& packet : sent) {
		if (!SentGameMessages<GameMessages::ModifyPlayerZoneStatistic>({ packet }).empty()) statistics.push_back(packet);
	}
	ASSERT_EQ(statistics.size(), 1u);
	EXPECT_EQ(statistics[0].sysAddr, ClientAddress());
	EXPECT_FALSE(statistics[0].broadcast);
	EXPECT_PACKET_EQ(FromHex(
		"53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 16 04 0a 00 00 00 28 80 3a 80 34 80 31 80 35 80 21 00 3a 80 34 80 "
		"36 00 32 00 39 80 21 80 37 80 36 80 38 00 36 00 32 80 3a 00 32 80 32 00 40 40 00 00 29 a0 80", 547), FromCapture(statistics[0]));
}

// The same message for a completed achievement (sent from Mission::Complete).
TEST_F(QuickBuildCompleteTests, AchievementZoneStatisticMatchesLive) {
	const auto sent = Capture([&] { player->GetComponent<CharacterComponent>()->SendZoneStatisticIncrement(u"AchievementsCompleted"); });
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_PACKET_EQ(FromHex(
		"53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 16 04 0a 80 00 00 20 80 31 80 34 00 34 80 32 80 3b 00 32 80 36 80 "
		"32 80 37 00 3a 00 39 80 21 80 37 80 36 80 38 00 36 00 32 80 3a 00 32 80 32 00 40 40 00 00 29 a0 80", 563), FromCapture(sent[0]));
}

// A client lets go of a quickbuild: only the player that sent it, and not a build another player is doing.
TEST_F(QuickBuildCompleteTests, CancelIsOnlyForTheBuilderThatSentIt) {
	auto otherInfo = info;
	otherInfo.lot = 1;
	Entity other(0x1000000000000002LL, otherInfo);
	Character otherCharacter(2, nullptr);
	other.SetCharacter(&otherCharacter);
	other.AddComponent<CharacterComponent>(-1, &otherCharacter, ClientAddress());
	Game::entityManager->_addEntity(&other);

	auto deliver = [&](const LWOOBJID named, Entity* const sender) {
		GameMessages::RebuildCancel msg;
		msg.target = build->GetObjectID();
		msg.userID = named;
		GameMessages::NetGameMsgEvent<GameMessages::RebuildCancel> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return build->HandleMsg(event);
	};
	{ GameMessages::RequestUseEvent use(GameMessages::RequestUse{}, *player); quickBuild->OnRequestUse(use); }
	ASSERT_EQ(quickBuild->GetState(), eQuickBuildState::BUILDING);

	// Another player naming the builder, naming themselves, the sender naming another player, no player
	EXPECT_FALSE(deliver(player->GetObjectID(), &other));
	EXPECT_FALSE(deliver(other.GetObjectID(), &other));
	EXPECT_FALSE(deliver(other.GetObjectID(), player.get()));
	EXPECT_FALSE(deliver(player->GetObjectID(), nullptr));
	EXPECT_EQ(quickBuild->GetState(), eQuickBuildState::BUILDING);

	EXPECT_TRUE(deliver(player->GetObjectID(), player.get()));
	EXPECT_EQ(quickBuild->GetState(), eQuickBuildState::INCOMPLETE);

	// Nobody is building: the player's cancel goes on as before
	EXPECT_TRUE(deliver(player->GetObjectID(), player.get()));
	Game::entityManager->_removeEntity(other.GetObjectID());
	other.SetCharacter(nullptr);
}

// The zone summary names no player in every live message; one it names must be the sender.
TEST_F(QuickBuildCompleteTests, ZoneSummaryDismissedIsOnlyForTheSender) {
	auto* const trigger = build->AddComponent<TriggerComponent>(-1, "0:0");
	(void)trigger;
	auto deliver = [&](const LWOOBJID named, Entity* const sender) {
		GameMessages::ZoneSummaryDismissed msg;
		msg.target = build->GetObjectID();
		msg.playerID = named;
		GameMessages::NetGameMsgEvent<GameMessages::ZoneSummaryDismissed> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return build->HandleMsg(event);
	};
	EXPECT_FALSE(deliver(LWOOBJID_EMPTY, nullptr));
	EXPECT_FALSE(deliver(player->GetObjectID(), nullptr));
	EXPECT_FALSE(deliver(0x7777, player.get()));
	EXPECT_TRUE(deliver(LWOOBJID_EMPTY, player.get()));
	EXPECT_TRUE(deliver(player->GetObjectID(), player.get()));
}


// Live (GruntMonkey, Avant Gardens flags, idx 52000; LOT 5903): an update of a quick build whose own state did not
// change wrote neither its players nor its state (2 bits, 5,654 live updates); the players went only with a state
// change (1,620). This build has no destroyable component, so its 2 bits of that block come first.
TEST_F(QuickBuildCompleteTests, PlayersGoOnlyWithTheState) {
	RakNet::BitStream construction;
	quickBuild->Serialize(construction, true);
	RakNet::BitStream pending;
	quickBuild->Serialize(pending, false);
	RakNet::BitStream unchanged;
	quickBuild->Serialize(unchanged, false);
	EXPECT_EQ(ReplicaLiveBits::Of(unchanged), "0000");

	quickBuild->SetState(eQuickBuildState::BUILDING);
	RakNet::BitStream changed;
	quickBuild->Serialize(changed, false);
	const auto bits = ReplicaLiveBits::Of(changed);
	ASSERT_GT(bits.size(), 36u);
	EXPECT_EQ(bits.substr(0, 35), "001" + std::string(32, '0')); // the players block: no builder
	EXPECT_EQ(bits[35], '1'); // the state block
}

// The level's rebuild_reset_time replaces the row's whenever it is set, 0 included: a built one then stays built.
TEST_F(QuickBuildCompleteTests, LevelResetTimeOfZeroKeepsItBuilt) {
	build->SetVar<float>(u"rebuild_reset_time", 0.0f);
	quickBuild->LoadConfigData();
	EXPECT_EQ(quickBuild->GetResetTime(), 0.0f);

	Build();
	ASSERT_EQ(quickBuild->GetState(), eQuickBuildState::COMPLETED);
	for (int i = 0; i < 300; i++) quickBuild->Run(0.1f);
	EXPECT_EQ(quickBuild->GetState(), eQuickBuildState::COMPLETED);
}

// Without the key the reset time stays what it was.
TEST_F(QuickBuildCompleteTests, NoLevelResetTimeKeepsTheRows) {
	quickBuild->LoadConfigData();
	EXPECT_EQ(quickBuild->GetResetTime(), 20.0f);
}

// qbStrtBlt: built from the start, with no activator; its construction is a completed quickbuild's
TEST_F(QuickBuildCompleteTests, StartBuiltIsCompletedWithoutAnActivator) {
	quickBuild->DespawnActivator();
	build->SetVar<bool>(u"qbStrtBlt", true);
	quickBuild->LoadConfigData();
	EXPECT_EQ(quickBuild->GetState(), eQuickBuildState::COMPLETED);
	EXPECT_EQ(quickBuild->GetActivator(), nullptr);

	auto otherInfo = info;
	otherInfo.lot = 4717;
	Entity other(0x0102030405060709LL, otherInfo);
	auto* const completed = other.AddComponent<QuickBuildComponent>(-1);
	completed->DespawnActivator();
	completed->SetState(eQuickBuildState::COMPLETED);

	RakNet::BitStream startBuilt;
	quickBuild->Serialize(startBuilt, true);
	RakNet::BitStream expected;
	completed->Serialize(expected, true);
	EXPECT_EQ(ReplicaLiveBits::Of(startBuilt), ReplicaLiveBits::Of(expected));
}

// SetRebuildState(completed) on an open one: built as it stands, everyone told, no player.
TEST_F(QuickBuildCompleteTests, SetRebuildStateCompletesAnOpenOne) {
	ASSERT_EQ(quickBuild->GetState(), eQuickBuildState::OPEN);
	GameMessages::SetRebuildState set;
	set.target = build->GetObjectID();
	set.iState = static_cast<int32_t>(eQuickBuildState::COMPLETED);
	const auto sent = Capture([&] { build->HandleMsg(set); });
	EXPECT_EQ(quickBuild->GetState(), eQuickBuildState::COMPLETED);
	EXPECT_EQ(quickBuild->GetActivator(), nullptr);
	const auto notifies = SentGameMessages<GameMessages::RebuildNotifyState>(sent);
	ASSERT_EQ(notifies.size(), 1u);
	EXPECT_EQ(notifies[0].prevState, eQuickBuildState::OPEN);
	EXPECT_EQ(notifies[0].state, eQuickBuildState::COMPLETED);
	EXPECT_EQ(notifies[0].player, LWOOBJID_EMPTY);

	// Already in that state: nothing more
	const auto again = Capture([&] { build->HandleMsg(set); });
	EXPECT_TRUE(SentGameMessages<GameMessages::RebuildNotifyState>(again).empty());
}

// SetRebuildState(completed) while a player builds it: the player finishes it.
TEST_F(QuickBuildCompleteTests, SetRebuildStateFinishesABuildInProgress) {
	quickBuild->SetCompleteTime(100.0f);
	{ GameMessages::RequestUseEvent use(GameMessages::RequestUse{}, *player); quickBuild->OnRequestUse(use); }
	quickBuild->Run(0.1f);
	ASSERT_EQ(quickBuild->GetState(), eQuickBuildState::BUILDING);
	GameMessages::SetRebuildState set;
	set.target = build->GetObjectID();
	set.iState = static_cast<int32_t>(eQuickBuildState::COMPLETED);
	const auto sent = Capture([&] { build->HandleMsg(set); });
	EXPECT_EQ(quickBuild->GetState(), eQuickBuildState::COMPLETED);
	const auto enables = SentGameMessages<GameMessages::EnableRebuild>(sent);
	ASSERT_EQ(enables.size(), 1u);
	EXPECT_TRUE(enables[0].bSuccess);
	EXPECT_EQ(enables[0].user, player->GetObjectID());
}

// DisplayRebuildActivator: hiding removes the activator, showing makes it again
TEST_F(QuickBuildCompleteTests, DisplayRebuildActivatorHidesAndShowsIt) {
	ASSERT_NE(quickBuild->GetActivator(), nullptr);
	GameMessages::DisplayRebuildActivator display;
	display.target = build->GetObjectID();
	display.bShow = false;
	ASSERT_TRUE(build->HandleMsg(display));
	EXPECT_EQ(quickBuild->GetActivator(), nullptr);
	display.bShow = true;
	ASSERT_TRUE(build->HandleMsg(display));
	EXPECT_NE(quickBuild->GetActivator(), nullptr);
}

// quickbuild_single_build (the AG monument, flag 33): finishing it sets the builder's flag, and a player with the flag
// can't start it again (the client removes the activator for them)
TEST_F(QuickBuildCompleteTests, ASingleBuildSetsTheFlagAndIsNotBuiltAgain) {
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
	auto* const flags = player->AddComponent<FlagComponent>(-1);
	build->SetVar<bool>(u"quickbuild_single_build", true);
	build->SetVar<int32_t>(u"quickbuild_single_build_player_flag", 33);
	quickBuild->LoadConfigData();
	quickBuild->SetResetTime(20.0f);
	quickBuild->SetCompleteTime(0.0f);
	EXPECT_EQ(quickBuild->GetSingleBuildFlag(), 33);
	EXPECT_FALSE(quickBuild->IsSingleBuildDoneFor(*player));

	Build();
	ASSERT_EQ(quickBuild->GetState(), eQuickBuildState::COMPLETED);
	EXPECT_TRUE(flags->GetFlag(33));
	EXPECT_TRUE(quickBuild->IsSingleBuildDoneFor(*player));
}

// Without quickbuild_single_build its player flag key is not read
TEST_F(QuickBuildCompleteTests, AFlagWithoutSingleBuildIsNotSet) {
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
	auto* const flags = player->AddComponent<FlagComponent>(-1);
	build->SetVar<int32_t>(u"quickbuild_single_build_player_flag", 33);
	quickBuild->LoadConfigData();
	quickBuild->SetResetTime(20.0f);
	quickBuild->SetCompleteTime(0.0f);
	EXPECT_EQ(quickBuild->GetSingleBuildFlag(), 0);
	Build();
	ASSERT_EQ(quickBuild->GetState(), eQuickBuildState::COMPLETED);
	EXPECT_FALSE(flags->GetFlag(33));
}

// The level's compTime, tmeSmsh and rebuild_reset_time replace the RebuildComponent row's whenever they are set
TEST_F(QuickBuildCompleteTests, LevelTimesReplaceTheRow) {
	constexpr int32_t ROW = 99017;
	auto& rebuilds = CDClientManager::GetEntriesMutable<CDRebuildComponentTable>();
	CDRebuildComponent row{};
	row.id = ROW;
	row.reset_time = 30.0f;
	row.complete_time = 5.0f;
	row.time_before_smash = 10.0f;
	rebuilds.push_back(row);

	auto timedInfo = info;
	timedInfo.lot = 4717;
	Entity plain(0x0102030405060709LL, timedInfo);
	auto* const plainBuild = plain.AddComponent<QuickBuildComponent>(ROW);
	plainBuild->LoadDataFromTemplate();
	plainBuild->LoadConfigData();
	EXPECT_FLOAT_EQ(plainBuild->GetCompleteTime(), 5.0f);
	EXPECT_FLOAT_EQ(plainBuild->GetTimeBeforeSmash(), 10.0f);
	EXPECT_FLOAT_EQ(plainBuild->GetResetTime(), 30.0f);

	Entity timed(0x010203040506070ALL, timedInfo);
	timed.SetVar<float>(u"compTime", 0.0f);
	timed.SetVar<float>(u"tmeSmsh", 3.0f);
	timed.SetVar<float>(u"rebuild_reset_time", 0.0f);
	auto* const timedBuild = timed.AddComponent<QuickBuildComponent>(ROW);
	timedBuild->LoadDataFromTemplate();
	timedBuild->LoadConfigData();
	EXPECT_FLOAT_EQ(timedBuild->GetCompleteTime(), 0.0f);
	EXPECT_FLOAT_EQ(timedBuild->GetTimeBeforeSmash(), 3.0f);
	EXPECT_FLOAT_EQ(timedBuild->GetResetTime(), 0.0f);
	std::erase_if(rebuilds, [](const CDRebuildComponent& entry) { return entry.id == ROW; });
}

// The flag component keeps the player's flags: the <flag> section of the save (buckets, session flags, entries that
// are not numbers), setting and clearing flags, what the client is told and the PLAYER_FLAG missions.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDMissionTasksTable.h"
#include "CDMissionsTable.h"
#include "Entity.h"
#include "FlagComponent.h"
#include "GameMessages.h"
#include "MissionComponent.h"
#include "MissionMessages.h"
#include "Mission.h"
#include "MissionTask.h"
#include "eMissionState.h"
#include "eMissionTaskType.h"
#include "ePlayerFlag.h"
#include "tinyxml2.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>
#include <string>

using namespace GameMessageTestUtils;

namespace {
	std::string Print(const tinyxml2::XMLDocument& doc) {
		tinyxml2::XMLPrinter printer(nullptr, true);
		doc.Print(&printer);
		return printer.CStr();
	}

	constexpr uint32_t SESSION_FLAG = 9101;
	constexpr uint32_t FLAG_MISSION = 993001;
	constexpr uint32_t FLAG_TARGET = 700;
	constexpr uint32_t OTHER_FLAG_TARGET = 701;
	// A task whose target is also in its target group (as some live tasks are): two flags, 710 and 711
	constexpr uint32_t REPEATED_TARGET_MISSION = 993002;
	constexpr uint32_t REPEATED_TARGET = 710;
	// Like Frostburgh's mission 997: one task on a session-only flag, taskParam1 empty; and the same task with
	// taskParam1 "1", which keeps the progress already made
	constexpr uint32_t SESSION_FLAG_MISSION = 993003;
	constexpr uint32_t STICKY_SESSION_FLAG_MISSION = 993004;
}

class FlagComponentTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000007LL;
	std::unique_ptr<Entity> player;
	FlagComponent* flags{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		CDClientDatabase::ExecuteDML("INSERT INTO PlayerFlags VALUES (9101, 1, 0, 0);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		auto& missions = CDClientManager::GetEntriesMutable<CDMissionsTable>();
		for (const auto id : { FLAG_MISSION, 319u, REPEATED_TARGET_MISSION, SESSION_FLAG_MISSION, STICKY_SESSION_FLAG_MISSION }) {
			CDMissions row{};
			row.id = id;
			row.isMission = true;
			row.cooldownTime = -1;
			missions.push_back(row);
		}
		// One task: two flags
		CDMissionTasks task{};
		task.id = FLAG_MISSION;
		task.taskType = static_cast<uint32_t>(eMissionTaskType::PLAYER_FLAG);
		task.target = FLAG_TARGET;
		task.targetGroup = std::to_string(OTHER_FLAG_TARGET); // the task's flags are its target and its target group
		task.targetValue = 2;
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().push_back(task);
		task.id = REPEATED_TARGET_MISSION;
		task.target = REPEATED_TARGET;
		task.targetGroup = "710,711";
		task.targetValue = 2;
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().push_back(task);
		task.id = SESSION_FLAG_MISSION;
		task.target = 0;
		task.targetGroup = std::to_string(SESSION_FLAG);
		task.targetValue = 1;
		task.taskParam1 = "";
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().push_back(task);
		task.id = STICKY_SESSION_FLAG_MISSION;
		task.taskParam1 = "1";
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().push_back(task);

		player = std::make_unique<Entity>(PLAYER, info);
		flags = player->AddComponent<FlagComponent>(-1);
	}

	void TearDown() override {
		player.reset();
		CDClientManager::GetEntriesMutable<CDMissionsTable>().clear();
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().clear();
		TearDownDependencies();
	}

	void Load(tinyxml2::XMLDocument& doc, const std::string& xml) {
		ASSERT_EQ(doc.Parse(xml.c_str()), tinyxml2::XML_SUCCESS);
		flags->LoadFromSaveData(doc);
	}

	std::vector<GameMessages::NotifyClientFlagChange> Sent() {
		return SentGameMessages<GameMessages::NotifyClientFlagChange>(static_cast<dServerMock*>(Game::server)->GetSentPackets());
	}
};

// <flag><f id v/>: bit n of bucket id is flag id * 64 + n
TEST_F(FlagComponentTests, BucketsAreRead) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><flag><f id="0" v="5"/><f id="1" v="1"/></flag></obj>)");
	EXPECT_TRUE(flags->GetFlag(0));
	EXPECT_FALSE(flags->GetFlag(1));
	EXPECT_TRUE(flags->GetFlag(2));
	EXPECT_TRUE(flags->GetFlag(64));
	EXPECT_FALSE(flags->GetFlag(65));
	EXPECT_FALSE(flags->GetFlag(130));
}

// A save with no <flag> (or no <obj>) has none set, and saving adds the empty element
TEST_F(FlagComponentTests, SaveWithoutFlags) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><char cc="1"/></obj>)");
	EXPECT_FALSE(flags->GetFlag(0));
	EXPECT_FALSE(flags->GetFlag(64));
	flags->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><char cc="1"/><flag/></obj>)");

	tinyxml2::XMLDocument empty;
	Load(empty, R"(<nothing/>)");
	flags->WriteSaveData(empty);
	EXPECT_EQ(Print(empty), R"(<nothing/>)");
}

// A flag whose id or value is not a number must not stop the load: the numeric flags around it still load and the
// entry is written back as it was read
TEST_F(FlagComponentTests, NonNumericEntriesAreKept) {
	tinyxml2::XMLDocument doc;
	EXPECT_NO_FATAL_FAILURE(Load(doc, R"(<obj v="1"><flag><f id="0" v="5"/><f id="1" v="abc"/><f id="x" v="3"/><f id="2" v="99999999999999999999999"/><f id="3" v="1"/></flag></obj>)"));
	EXPECT_TRUE(flags->GetFlag(0));
	EXPECT_TRUE(flags->GetFlag(2));
	EXPECT_TRUE(flags->GetFlag(192));
	EXPECT_EQ(flags->GetRawFlagEntryCount(), 3u);
}

TEST_F(FlagComponentTests, NonNumericEntriesSurviveASave) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><flag><f id="0" v="5"/><f id="1" v="abc"/><f id="x" v="3"/><s si="7"/></flag></obj>)");
	flags->WriteSaveData(doc);
	const auto xml = Print(doc);
	EXPECT_EQ(xml, R"(<obj v="1"><flag><f id="0" v="5"/><s si="7"/><f id="1" v="abc"/><f id="x" v="3"/></flag></obj>)");

	// Loading what was written gives the same flags and still keeps the two raw entries; a second save changes nothing
	Entity reloaded(PLAYER + 1, info);
	auto* const reloadedFlags = reloaded.AddComponent<FlagComponent>(-1);
	tinyxml2::XMLDocument again;
	ASSERT_EQ(again.Parse(xml.c_str()), tinyxml2::XML_SUCCESS);
	reloadedFlags->LoadFromSaveData(again);
	EXPECT_TRUE(reloadedFlags->GetFlag(0));
	EXPECT_EQ(reloadedFlags->GetRawFlagEntryCount(), 2u);
	reloadedFlags->WriteSaveData(again);
	EXPECT_EQ(Print(again), xml);
}

// A <flag> child that is neither a bucket (id and v) nor a session flag (a numeric si) is kept whole as read and
// written back after the rest; the client reads only <f> and <s>, so it changes nothing there
TEST_F(FlagComponentTests, OtherEntriesAreKept) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><flag><f id="0" v="5"/><f/><x a="1"><y/></x><s si="7"/><f id="4"/><s si="abc"/><s/></flag></obj>)");
	EXPECT_TRUE(flags->GetFlag(0));
	EXPECT_EQ(flags->GetSessionFlags().size(), 1u);
	EXPECT_EQ(flags->GetRawFlagEntryCount(), 0u);
	flags->WriteSaveData(doc);
	const auto xml = Print(doc);
	EXPECT_EQ(xml, R"(<obj v="1"><flag><f id="0" v="5"/><s si="7"/><f/><x a="1"><y/></x><f id="4"/><s si="abc"/><s/></flag></obj>)");

	// Reloading what was written keeps them again and a second save is the same
	Entity reloaded(PLAYER + 1, info);
	auto* const reloadedFlags = reloaded.AddComponent<FlagComponent>(-1);
	tinyxml2::XMLDocument again;
	ASSERT_EQ(again.Parse(xml.c_str()), tinyxml2::XML_SUCCESS);
	reloadedFlags->LoadFromSaveData(again);
	EXPECT_TRUE(reloadedFlags->GetFlag(0));
	reloadedFlags->WriteSaveData(again);
	EXPECT_EQ(Print(again), xml);
}

TEST_F(FlagComponentTests, SetAndClear) {
	flags->SetFlag(70, true);
	flags->SetFlag(71, true);
	EXPECT_TRUE(flags->GetFlag(70));
	EXPECT_TRUE(flags->GetFlag(71));
	EXPECT_EQ(flags->GetFlagBuckets().at(1), (1ULL << 6) | (1ULL << 7));
	flags->SetFlag(70, false);
	EXPECT_FALSE(flags->GetFlag(70));
	EXPECT_TRUE(flags->GetFlag(71));
	// A bucket stays when its last flag is cleared, as 0; clearing in a bucket that is not there adds none
	flags->SetFlag(71, false);
	EXPECT_EQ(flags->GetFlagBuckets().at(1), 0u);
	flags->SetFlag(200, false);
	EXPECT_FALSE(flags->GetFlagBuckets().contains(3));

	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj v="1"/>)"), tinyxml2::XML_SUCCESS);
	flags->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><flag><f id="1" v="0"/></flag></obj>)");
}

// The highest bit of a bucket
TEST_F(FlagComponentTests, LastBitOfABucket) {
	flags->SetFlag(127, true);
	EXPECT_EQ(flags->GetFlagBuckets().at(1), 1ULL << 63);
	EXPECT_FALSE(flags->GetFlag(128));
}

// A session-only flag is kept apart from the buckets and saved as <s si/>
TEST_F(FlagComponentTests, SessionFlags) {
	flags->SetFlag(SESSION_FLAG, true);
	EXPECT_TRUE(flags->GetFlag(SESSION_FLAG));
	EXPECT_TRUE(flags->GetFlagBuckets().empty());
	EXPECT_TRUE(flags->GetSessionFlags().contains(SESSION_FLAG));

	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj v="1"/>)"), tinyxml2::XML_SUCCESS);
	flags->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><flag><s si="9101"/></flag></obj>)");

	flags->SetFlag(SESSION_FLAG, false);
	EXPECT_FALSE(flags->GetFlag(SESSION_FLAG));
	flags->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><flag/></obj>)");
}

// The client is told of every change, and of nothing when the flag was already so
TEST_F(FlagComponentTests, TheClientIsToldOfChanges) {
	flags->SetFlag(70, true);
	flags->SetFlag(70, true);
	flags->SetFlag(70, false);
	flags->SetFlag(70, false);
	flags->SetFlag(SESSION_FLAG, true);
	const auto sent = Sent();
	ASSERT_EQ(sent.size(), 3u);
	EXPECT_EQ(sent[0].target, PLAYER);
	EXPECT_EQ(sent[0].iFlagID, 70u);
	EXPECT_TRUE(sent[0].bFlag);
	EXPECT_EQ(sent[1].iFlagID, 70u);
	EXPECT_FALSE(sent[1].bFlag);
	EXPECT_EQ(sent[2].iFlagID, SESSION_FLAG);
	EXPECT_TRUE(sent[2].bFlag);
}

// Setting a flag progresses the player's PLAYER_FLAG tasks that name it; clearing one does not
TEST_F(FlagComponentTests, SettingAFlagProgressesTheFlagMissions) {
	auto* const missions = player->AddComponent<MissionComponent>(-1);
	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj v="1"><mis><done/><cur><m id="993001"><sv v="0"/></m></cur></mis></obj>)"), tinyxml2::XML_SUCCESS);
	missions->LoadFromSaveData(doc);
	auto* const mission = missions->GetMission(FLAG_MISSION);
	ASSERT_NE(mission, nullptr);
	ASSERT_EQ(mission->GetTasks().size(), 1u);

	flags->SetFlag(FLAG_TARGET, true);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 1u);
	flags->SetFlag(FLAG_TARGET, false);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 1u);
}

// A mission's flag task counts the flags that are set when the missions load: the flags load first
TEST_F(FlagComponentTests, MissionsLoadedAfterTheFlagsCountThem) {
	tinyxml2::XMLDocument doc;
	const auto bucket = std::to_string((1ULL << (FLAG_TARGET % 64)) | (1ULL << (OTHER_FLAG_TARGET % 64)));
	Load(doc, R"(<obj v="1"><flag><f id=")" + std::to_string(FLAG_TARGET / 64) + R"(" v=")" + bucket + R"("/></flag><mis><done/><cur><m id="993001"><sv v="0"/></m></cur></mis></obj>)");
	auto* const missions = player->AddComponent<MissionComponent>(-1);
	missions->LoadFromSaveData(doc);
	auto* const mission = missions->GetMission(FLAG_MISSION);
	ASSERT_NE(mission, nullptr);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 2u);
}

// A task whose target is also in its target group counts that flag once: with only it set, one of the two flags is
// done when the flags were loaded before the mission
TEST_F(FlagComponentTests, ATargetAlsoInTheGroupCountsOnce) {
	const auto bucket = std::to_string(1ULL << (REPEATED_TARGET % 64));
	const auto flagXml = R"(<flag><f id=")" + std::to_string(REPEATED_TARGET / 64) + R"(" v=")" + bucket + R"("/></flag>)";
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1">)" + flagXml + R"(<mis><done/><cur><m id="993002"><sv v="0"/></m></cur></mis></obj>)");
	auto* const missions = player->AddComponent<MissionComponent>(-1);
	missions->LoadFromSaveData(doc);
	auto* const mission = missions->GetMission(REPEATED_TARGET_MISSION);
	ASSERT_NE(mission, nullptr);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 1u);
	EXPECT_FALSE(mission->GetTasks()[0]->IsComplete());

	// Setting the flag again changes nothing; the other flag finishes the task
	flags->SetFlag(REPEATED_TARGET, true);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 1u);
	flags->SetFlag(REPEATED_TARGET + 1, true);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 2u);
	EXPECT_TRUE(mission->GetTasks()[0]->IsComplete());
}

// and when a mission catches up on the flags already set (as when it is accepted)
TEST_F(FlagComponentTests, ATargetAlsoInTheGroupCountsOnceOnCatchup) {
	auto* const missions = player->AddComponent<MissionComponent>(-1);
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><mis><done/><cur><m id="993002"><sv v="0"/></m></cur></mis></obj>)");
	missions->LoadFromSaveData(doc);
	auto* const mission = missions->GetMission(REPEATED_TARGET_MISSION);
	ASSERT_NE(mission, nullptr);
	ASSERT_EQ(mission->GetTasks()[0]->GetProgress(), 0u);

	// The flag is set without the missions hearing of it, then the mission is accepted and catches up
	tinyxml2::XMLDocument flagDoc;
	Load(flagDoc, R"(<obj v="1"><flag><f id=")" + std::to_string(REPEATED_TARGET / 64) + R"(" v=")" + std::to_string(1ULL << (REPEATED_TARGET % 64)) + R"("/></flag></obj>)");
	ASSERT_TRUE(flags->GetFlag(REPEATED_TARGET));
	mission->Accept();
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 1u);
	EXPECT_FALSE(mission->GetTasks()[0]->IsComplete());
}

TEST_F(FlagComponentTests, RetroactiveFactionFlag) {
	flags->SetRetroactiveFlags();
	EXPECT_FALSE(flags->GetFlag(ePlayerFlag::JOINED_A_FACTION));
	flags->SetFlag(ePlayerFlag::PARADOX_FACTION, true);
	flags->SetRetroactiveFlags();
	EXPECT_TRUE(flags->GetFlag(ePlayerFlag::JOINED_A_FACTION));
}

// The Avant Gardens finish line is built for a player who finished mission 319
TEST_F(FlagComponentTests, FinishLineFlagOnLoad) {
	flags->OnPlayerLoaded(); // no missions
	EXPECT_FALSE(flags->GetFlag(ePlayerFlag::AG_FINISH_LINE_BUILT));

	auto* const missions = player->AddComponent<MissionComponent>(-1);
	flags->OnPlayerLoaded(); // 319 not done
	EXPECT_FALSE(flags->GetFlag(ePlayerFlag::AG_FINISH_LINE_BUILT));

	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj v="1"><mis><done><m id="319" state="8" cct="1" cts="1"/></done><cur/></mis></obj>)"), tinyxml2::XML_SUCCESS);
	missions->LoadFromSaveData(doc);
	ASSERT_GE(missions->GetMissionState(319), eMissionState::READY_TO_COMPLETE);
	flags->OnPlayerLoaded();
	EXPECT_TRUE(flags->GetFlag(ePlayerFlag::AG_FINISH_LINE_BUILT));
}

// At the character list the session flags of the last session are taken out of the save; the rest stays as it was
TEST_F(FlagComponentTests, ClearSessionFlags) {
	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj v="1"><flag><s si="1"/><f id="0" v="5"/><s si="2"/><f id="x" v="y"/></flag></obj>)"), tinyxml2::XML_SUCCESS);
	EXPECT_TRUE(FlagComponent::ClearSessionFlags(doc, "name", 1));
	EXPECT_EQ(Print(doc), R"(<obj v="1"><flag><f id="0" v="5"/><f id="x" v="y"/></flag></obj>)");
	EXPECT_FALSE(FlagComponent::ClearSessionFlags(doc, "name", 1));

	tinyxml2::XMLDocument noFlags;
	ASSERT_EQ(noFlags.Parse(R"(<obj v="1"/>)"), tinyxml2::XML_SUCCESS);
	EXPECT_FALSE(FlagComponent::ClearSessionFlags(noFlags, "name", 1));
}

// Frostburgh's race mission across a relog: the task was done (flag set) and the mission ready to turn in, then the
// session flag was cleared at the character list. The client counts the task again on load (0 of 1, the mission
// active), so the server does the same, saves that, and the next time the flag is set the mission is ready again.
TEST_F(FlagComponentTests, ASessionFlagTaskIsCountedAgainOnLoad) {
	const auto readyToComplete = std::to_string(static_cast<int32_t>(eMissionState::READY_TO_COMPLETE));
	const auto xml = R"(<obj v="1"><flag/><mis><done/><cur><m id="993003" state=")" + readyToComplete + R"("><sv v="1"/></m></cur></mis></obj>)";
	tinyxml2::XMLDocument doc;
	Load(doc, xml);
	auto* const missions = player->AddComponent<MissionComponent>(-1);
	missions->LoadFromSaveData(doc);
	auto* const mission = missions->GetMission(SESSION_FLAG_MISSION);
	ASSERT_NE(mission, nullptr);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 0u);
	EXPECT_EQ(mission->GetMissionState(), eMissionState::ACTIVE);

	// Saved as counted: the client is sent 0 of 1
	missions->WriteSaveData(doc);
	const auto* const savedMission = doc.FirstChildElement("obj")->FirstChildElement("mis")->FirstChildElement("cur")->FirstChildElement("m");
	ASSERT_NE(savedMission, nullptr) << Print(doc);
	EXPECT_EQ(savedMission->UnsignedAttribute("id"), SESSION_FLAG_MISSION);
	EXPECT_EQ(savedMission->IntAttribute("state"), static_cast<int32_t>(eMissionState::ACTIVE));
	ASSERT_NE(savedMission->FirstChildElement("sv"), nullptr);
	EXPECT_EQ(savedMission->FirstChildElement("sv")->UnsignedAttribute("v"), 0u);

	// and loads the same way again
	auto reloaded = std::make_unique<Entity>(PLAYER + 1, info);
	auto* const reloadedFlags = reloaded->AddComponent<FlagComponent>(-1);
	reloadedFlags->LoadFromSaveData(doc);
	auto* const reloadedMissions = reloaded->AddComponent<MissionComponent>(-1);
	reloadedMissions->LoadFromSaveData(doc);
	ASSERT_NE(reloadedMissions->GetMission(SESSION_FLAG_MISSION), nullptr);
	EXPECT_EQ(reloadedMissions->GetMission(SESSION_FLAG_MISSION)->GetTasks()[0]->GetProgress(), 0u);
	EXPECT_EQ(reloadedMissions->GetMission(SESSION_FLAG_MISSION)->GetMissionState(), eMissionState::ACTIVE);

	// Winning the race again sets the flag: the task is done and the mission ready to turn in
	flags->SetFlag(SESSION_FLAG, true);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 1u);
	EXPECT_EQ(mission->GetMissionState(), eMissionState::READY_TO_COMPLETE);
}

// With the session flag still set (a world change, not a relog) the task stays done and the mission ready
TEST_F(FlagComponentTests, ASessionFlagTaskStaysDoneWhileTheFlagIsSet) {
	const auto readyToComplete = std::to_string(static_cast<int32_t>(eMissionState::READY_TO_COMPLETE));
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><flag><s si="9101"/></flag><mis><done/><cur><m id="993003" state=")" + readyToComplete + R"("><sv v="1"/></m></cur></mis></obj>)");
	auto* const missions = player->AddComponent<MissionComponent>(-1);
	missions->LoadFromSaveData(doc);
	auto* const mission = missions->GetMission(SESSION_FLAG_MISSION);
	ASSERT_NE(mission, nullptr);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 1u);
	EXPECT_EQ(mission->GetMissionState(), eMissionState::READY_TO_COMPLETE);
}

// taskParam1 "1": the count can raise the saved progress but not lower it, so the cleared flag keeps the task done
TEST_F(FlagComponentTests, ATaskWithParameterOneKeepsItsProgress) {
	const auto readyToComplete = std::to_string(static_cast<int32_t>(eMissionState::READY_TO_COMPLETE));
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><flag/><mis><done/><cur><m id="993004" state=")" + readyToComplete + R"("><sv v="1"/></m></cur></mis></obj>)");
	auto* const missions = player->AddComponent<MissionComponent>(-1);
	missions->LoadFromSaveData(doc);
	auto* const mission = missions->GetMission(STICKY_SESSION_FLAG_MISSION);
	ASSERT_NE(mission, nullptr);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 1u);
	EXPECT_EQ(mission->GetMissionState(), eMissionState::READY_TO_COMPLETE);

	missions->WriteSaveData(doc);
	EXPECT_NE(Print(doc).find(R"(id="993004"><sv v="1"/></m>)"), std::string::npos) << Print(doc);

	// An active one with no progress saved is raised by a flag that is set
	tinyxml2::XMLDocument active;
	auto other = std::make_unique<Entity>(PLAYER + 2, info);
	auto* const otherFlags = other->AddComponent<FlagComponent>(-1);
	ASSERT_EQ(active.Parse(R"(<obj v="1"><flag><s si="9101"/></flag><mis><done/><cur><m id="993004" state="2"><sv v="0"/></m></cur></mis></obj>)"), tinyxml2::XML_SUCCESS);
	otherFlags->LoadFromSaveData(active);
	auto* const otherMissions = other->AddComponent<MissionComponent>(-1);
	otherMissions->LoadFromSaveData(active);
	ASSERT_NE(otherMissions->GetMission(STICKY_SESSION_FLAG_MISSION), nullptr);
	EXPECT_EQ(otherMissions->GetMission(STICKY_SESSION_FLAG_MISSION)->GetTasks()[0]->GetProgress(), 1u);
	EXPECT_EQ(otherMissions->GetMission(STICKY_SESSION_FLAG_MISSION)->GetMissionState(), eMissionState::READY_TO_COMPLETE);
}

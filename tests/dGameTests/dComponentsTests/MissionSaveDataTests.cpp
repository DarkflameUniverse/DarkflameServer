// The charxml <mis> element: the completed list <done>, the running list <cur> and what each holds, written and read
// back, and read from saves that lack parts of it.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDMissionTasksTable.h"
#include "CDMissionsTable.h"
#include "Entity.h"
#include "GameMessages.h"
#include "Mission.h"
#include "MissionComponent.h"
#include "MissionTask.h"
#include "eMissionState.h"
#include "eMissionTaskType.h"

#include "tinyxml2.h"

#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class MissionSaveDataTests : public GameDependenciesTest {
protected:
	static constexpr uint32_t PLAIN = 994001;   // a mission with two tasks
	static constexpr uint32_t COLLECT = 994002; // a collection task (stores each collected item)
	static constexpr uint32_t ACHIEVE = 994003; // not a mission (an achievement)

	std::unique_ptr<Entity> player;
	MissionComponent* missions{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:"); // MissionComponent counts the achievements
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		auto& rows = CDClientManager::GetEntriesMutable<CDMissionsTable>();
		rows.push_back(Row(PLAIN, true));
		rows.push_back(Row(COLLECT, true));
		rows.push_back(Row(ACHIEVE, false));
		auto& tasks = CDClientManager::GetEntriesMutable<CDMissionTasksTable>();
		tasks.push_back(Task(PLAIN, eMissionTaskType::GATHER, 5));
		tasks.push_back(Task(PLAIN, eMissionTaskType::GATHER, 7));
		tasks.push_back(Task(COLLECT, eMissionTaskType::COLLECTION, 5));
		player = std::make_unique<Entity>(60, info);
		missions = player->AddComponent<MissionComponent>(-1);
	}

	void TearDown() override {
		player.reset();
		CDClientManager::GetEntriesMutable<CDMissionsTable>().clear();
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().clear();
		TearDownDependencies();
	}

	static CDMissions Row(const uint32_t id, const bool isMission) {
		CDMissions row{};
		row.id = id;
		row.isMission = isMission;
		row.cooldownTime = -1;
		return row;
	}

	static CDMissionTasks Task(const uint32_t id, const eMissionTaskType type, const int32_t targetValue) {
		CDMissionTasks task{};
		task.id = id;
		task.taskType = static_cast<uint32_t>(type);
		task.target = 1;
		task.targetValue = targetValue;
		return task;
	}

	static std::string Print(const tinyxml2::XMLDocument& doc) {
		tinyxml2::XMLPrinter printer(nullptr, true);
		doc.Print(&printer);
		return printer.CStr();
	}

	// Loads the save, writes it again and returns what <mis> holds
	std::string Resave(const std::string& save, tinyxml2::XMLDocument& doc) {
		EXPECT_EQ(doc.Parse(save.c_str()), tinyxml2::XML_SUCCESS);
		missions->LoadFromSaveData(doc);
		missions->WriteSaveData(doc);
		return Print(doc);
	}
};

// A completed mission: state, how often it was completed and when
TEST_F(MissionSaveDataTests, CompletedMissionRoundTrips) {
	tinyxml2::XMLDocument doc;
	EXPECT_EQ(Resave(R"(<obj v="1"><mis><done><m id="994001" state="8" cct="2" cts="1234"/></done><cur/></mis></obj>)", doc),
		R"(<obj v="1"><mis><done><m state="8" id="994001" cct="2" cts="1234"/></done><cur/><ts/></mis></obj>)");
	const auto* const mission = missions->GetMission(PLAIN);
	ASSERT_NE(mission, nullptr);
	EXPECT_EQ(mission->GetCompletions(), 2u);
	EXPECT_EQ(mission->GetTimestamp(), 1234u);
	EXPECT_TRUE(mission->IsComplete());
}

// A running mission: its order, state, viewed flag and the progress of each task
TEST_F(MissionSaveDataTests, RunningMissionRoundTrips) {
	tinyxml2::XMLDocument doc;
	EXPECT_EQ(Resave(R"(<obj><mis><done/><cur><m id="994001" o="3" state="2" v="1"><sv v="2"/><sv v="6"/></m></cur></mis></obj>)", doc),
		R"(<obj><mis><done/><cur><m o="3" state="2" id="994001" v="1"><sv v="2"/><sv v="6"/></m></cur><ts/></mis></obj>)");
	const auto* const mission = missions->GetMission(PLAIN);
	ASSERT_NE(mission, nullptr);
	EXPECT_TRUE(mission->GetViewed());
	ASSERT_EQ(mission->GetTasks().size(), 2u);
	EXPECT_EQ(mission->GetTasks()[0]->GetProgress(), 2u);
	EXPECT_EQ(mission->GetTasks()[1]->GetProgress(), 6u);
}

// The viewed flag is a number or "true"; missing or 0 is not viewed and is not written
TEST_F(MissionSaveDataTests, ViewedFlagReadsTheClientsForms) {
	const std::vector<std::pair<std::string, bool>> forms = { { "true", true }, { "TRUE", true }, { "1", true }, { "0", false }, { "false", false } };
	for (const auto& [value, expected] : forms) {
		tinyxml2::XMLDocument doc;
		const auto save = std::string(R"(<obj><mis><done/><cur><m id="994001" state="2" v=")") + value + R"("><sv v="0"/><sv v="0"/></m></cur></mis></obj>)";
		Resave(save, doc);
		EXPECT_EQ(missions->GetMission(PLAIN)->GetViewed(), expected) << value;
	}
}

// An achievement is not a mission: it has no order in <cur>
TEST_F(MissionSaveDataTests, AchievementHasNoOrder) {
	tinyxml2::XMLDocument doc;
	EXPECT_EQ(Resave(R"(<obj><mis><done/><cur><m id="994003" state="2"/></cur></mis></obj>)", doc),
		R"(<obj><mis><done/><cur><m state="2" id="994003"/></cur><ts/></mis></obj>)");
}

// A collection task keeps the collected items after its progress
TEST_F(MissionSaveDataTests, CollectedItemsRoundTrip) {
	tinyxml2::XMLDocument doc;
	EXPECT_EQ(Resave(R"(<obj><mis><done/><cur><m id="994002" o="1" state="2"><sv v="2"/><sv v="11"/><sv v="12"/></m></cur></mis></obj>)", doc),
		R"(<obj><mis><done/><cur><m o="1" state="2" id="994002"><sv v="2"/><sv v="11"/><sv v="12"/></m></cur><ts/></mis></obj>)");
	const auto& tasks = missions->GetMission(COLLECT)->GetTasks();
	ASSERT_EQ(tasks.size(), 1u);
	EXPECT_EQ(tasks[0]->GetUnique(), (std::vector<uint32_t>{ 11, 12 }));
}

// A mission completed before and running again is in both lists
TEST_F(MissionSaveDataTests, RepeatedMissionIsInBothLists) {
	tinyxml2::XMLDocument doc;
	EXPECT_EQ(Resave(R"(<obj><mis><done><m id="994001" state="12" cct="1" cts="99"/></done><cur><m id="994001" o="2" state="12"><sv v="5"/><sv v="1"/></m></cur></mis></obj>)", doc),
		R"(<obj><mis><done><m state="12" id="994001" cct="1" cts="99"/></done><cur><m o="2" state="12" id="994001"><sv v="5"/><sv v="1"/></m></cur><ts/></mis></obj>)");
}

// A save with no <mis> loads no missions and is left as it was
TEST_F(MissionSaveDataTests, SaveWithoutTheElementLoadsNothing) {
	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj v="1"/>)"), tinyxml2::XML_SUCCESS);
	missions->LoadFromSaveData(doc);
	EXPECT_EQ(missions->GetMission(PLAIN), nullptr);
	missions->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><mis><done/><cur/><ts/></mis></obj>)");
}

// A <mis> with neither list loads nothing and gains both
TEST_F(MissionSaveDataTests, EmptyElementGainsTheLists) {
	tinyxml2::XMLDocument doc;
	EXPECT_EQ(Resave(R"(<obj><mis/></obj>)", doc), R"(<obj><mis><done/><cur/><ts/></mis></obj>)");
}

// A completed mission with no count or time (a save from before they were written) loads as never completed
TEST_F(MissionSaveDataTests, CompletedWithoutCountLoadsAsZero) {
	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj><mis><done><m id="994001" state="8"/></done><cur/></mis></obj>)"), tinyxml2::XML_SUCCESS);
	missions->LoadFromSaveData(doc);
	const auto* const mission = missions->GetMission(PLAIN);
	ASSERT_NE(mission, nullptr);
	EXPECT_EQ(mission->GetCompletions(), 0u);
	EXPECT_EQ(mission->GetTimestamp(), 0u);
}

// A running mission with fewer task entries than the mission has keeps the rest at 0
TEST_F(MissionSaveDataTests, MissingTaskEntriesStayAtZero) {
	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj><mis><done/><cur><m id="994001" o="1" state="2"><sv v="3"/></m></cur></mis></obj>)"), tinyxml2::XML_SUCCESS);
	missions->LoadFromSaveData(doc);
	const auto& tasks = missions->GetMission(PLAIN)->GetTasks();
	ASSERT_EQ(tasks.size(), 2u);
	EXPECT_EQ(tasks[0]->GetProgress(), 3u);
	EXPECT_EQ(tasks[1]->GetProgress(), 0u);
}

// A mission with no row in the client database is written back as it was read, with its own id (it used to be saved
// with the default row's id and without its progress)
TEST_F(MissionSaveDataTests, MissionWithoutARowKeepsItsIdAndData) {
	tinyxml2::XMLDocument doc;
	EXPECT_EQ(Resave(R"(<obj><mis><done><m id="888001" state="8" cct="3" cts="99"/></done><cur><m id="888002" o="4" state="2" v="1"><sv v="6"/><sv v="7"/></m></cur></mis></obj>)", doc),
		R"(<obj><mis><done><m id="888001" state="8" cct="3" cts="99"/></done><cur><m id="888002" o="4" state="2" v="1"><sv v="6"/><sv v="7"/></m></cur><ts/></mis></obj>)");
}

// Known and unknown missions in one save: the known ones are written as before, the unknown one unchanged, and a
// second load and save changes nothing
TEST_F(MissionSaveDataTests, UnknownMissionRoundTripsNextToKnownOnes) {
	const std::string save = R"(<obj><mis><done/><cur><m id="888003" state="2"><sv v="1"/></m><m id="994001" o="3" state="2"><sv v="2"/><sv v="6"/></m></cur></mis></obj>)";
	tinyxml2::XMLDocument doc;
	const auto first = Resave(save, doc);
	EXPECT_NE(first.find(R"(<m id="888003" state="2"><sv v="1"/></m>)"), std::string::npos) << first;
	EXPECT_NE(first.find(R"(<m o="3" state="2" id="994001")"), std::string::npos) << first;
	EXPECT_EQ(first.find("4294967295"), std::string::npos) << first;

	// A second character component loading the saved xml saves it again
	Entity next(61, info);
	auto* const component = next.AddComponent<MissionComponent>(-1);
	tinyxml2::XMLDocument again;
	ASSERT_EQ(again.Parse(first.c_str()), tinyxml2::XML_SUCCESS);
	component->LoadFromSaveData(again);
	component->WriteSaveData(again);
	const auto second = Print(again);
	EXPECT_NE(second.find(R"(<m id="888003" state="2"><sv v="1"/></m>)"), std::string::npos) << second;
	EXPECT_NE(second.find(R"(<m o="3" state="2" id="994001")"), std::string::npos) << second;
	EXPECT_EQ(second.size(), first.size());
}

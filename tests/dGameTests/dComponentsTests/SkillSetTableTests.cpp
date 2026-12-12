// SkillSets and a projectile launcher's skill load out (ProjectileLauncherComponent, SkillLoadOut, SkillLoadLevels)
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDSkillSetsTable.h"

#include <gtest/gtest.h>

namespace {
	void CreateTables() {
		CDClientDatabase::ExecuteDML("CREATE TABLE SkillSets (id INTEGER, slot1 INTEGER, slot2 INTEGER, slot3 INTEGER, slot4 INTEGER, priority REAL, description TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ProjectileLauncherComponent (id INTEGER, skillLoadOutID INTEGER, description TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE SkillLoadOut (id INTEGER, loadLevel1 INTEGER, loadLevel2 INTEGER, loadLevel3 INTEGER, loadLevel4 INTEGER, loadLevel5 INTEGER, description TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE SkillLoadLevels (id INTEGER, skillSetID INTEGER, reticleSlot1 INTEGER, reticleSlot2 INTEGER, reticleSlot3 INTEGER, reticleSlot4 INTEGER, description TEXT);");
		// The client's catapult rows
		CDClientDatabase::ExecuteDML("INSERT INTO SkillSets VALUES (5, 1655, NULL, NULL, NULL, 100.0, 'catapult'), (6, 1754, 1655, 1348, NULL, 100.0, 'mini catapult'), (7, 1737, 1348, NULL, 1648, 100.0, ''), (11, 1653, NULL, NULL, NULL, 100.0, '');");
		CDClientDatabase::ExecuteDML("INSERT INTO ProjectileLauncherComponent VALUES (1, 1, 'test'), (2, 2, 'test');");
		CDClientDatabase::ExecuteDML("INSERT INTO SkillLoadOut VALUES (1, 1, 4, NULL, NULL, NULL, 'PROTO Catapult'), (2, 2, 2, 2, NULL, NULL, '');");
		CDClientDatabase::ExecuteDML("INSERT INTO SkillLoadLevels VALUES (1, 5, 10103, NULL, NULL, NULL, ''), (2, 6, 86, 86, 86, NULL, ''), (3, 5, 86, 86, 86, NULL, ''), (4, 11, 10103, NULL, NULL, NULL, '');");
	}
}

TEST(SkillSetTables, ReadTheClientsRows) {
	CDClientDatabase::Connect(":memory:");
	CreateTables();
	CDSkillSetsTable::Instance().LoadValuesFromDatabase();
	CDProjectileLauncherComponentTable::Instance().LoadValuesFromDatabase();

	const auto* const catapult = CDClientManager::GetTable<CDSkillSetsTable>()->Get(5);
	ASSERT_NE(catapult, nullptr);
	EXPECT_EQ(catapult->slots, (std::array<int32_t, 4>{ 1655, 0, 0, 0 }));
	EXPECT_FLOAT_EQ(catapult->priority, 100.0f);
	const auto* const mini = CDClientManager::GetTable<CDSkillSetsTable>()->Get(7);
	ASSERT_NE(mini, nullptr);
	EXPECT_EQ(mini->slots, (std::array<int32_t, 4>{ 1737, 1348, 0, 1648 }));
	EXPECT_EQ(CDClientManager::GetTable<CDSkillSetsTable>()->Get(99), nullptr);

	// Launcher 1: level 1 is the normal shot's set, level 2 the super shot's; no more levels
	const auto* const launchers = CDClientManager::GetTable<CDProjectileLauncherComponentTable>();
	EXPECT_EQ(launchers->GetSkillSetID(1, 1), 5);
	EXPECT_EQ(launchers->GetSkillSetID(1, 2), 11);
	EXPECT_EQ(launchers->GetSkillSetID(1, 3), 0);
	EXPECT_EQ(launchers->GetSkillSetID(1, 0), 0);
	EXPECT_EQ(launchers->GetSkillSetID(1, 6), 0);
	EXPECT_EQ(launchers->GetSkillSetID(2, 3), 6);
	EXPECT_EQ(launchers->GetSkillSetID(3, 1), 0);
	CDClientDatabase::Disconnect();
}

// A CDClient without the tables has no sets and no load outs, and loading it is no error
TEST(SkillSetTables, MissingTablesLoadNothing) {
	CDClientDatabase::Connect(":memory:");
	CDClientManager::GetEntriesMutable<CDSkillSetsTable>().insert_or_assign(5, CDSkillSet{});
	CDClientManager::GetEntriesMutable<CDProjectileLauncherComponentTable>().insert_or_assign(1, std::array<int32_t, 5>{ 5 });
	EXPECT_NO_THROW(CDSkillSetsTable::Instance().LoadValuesFromDatabase());
	EXPECT_NO_THROW(CDProjectileLauncherComponentTable::Instance().LoadValuesFromDatabase());
	EXPECT_EQ(CDClientManager::GetTable<CDSkillSetsTable>()->Get(5), nullptr);
	EXPECT_EQ(CDClientManager::GetTable<CDProjectileLauncherComponentTable>()->GetSkillSetID(1, 1), 0);
	CDClientDatabase::Disconnect();
}

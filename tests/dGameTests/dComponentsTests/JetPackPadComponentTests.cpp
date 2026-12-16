// The jetpack pad (component 29, ArcadeComponent): its JetPackPadComponent row and what the pad does for its players
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDJetPackPadComponentTable.h"

#include <gtest/gtest.h>

namespace {
	// The four rows of the client's table, as it ships them (an empty LOT column is NULL)
	void LoadJetPackPadRows() {
		if (!CDClientDatabase::isConnected) CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("DROP TABLE IF EXISTS JetPackPadComponent;");
		CDClientDatabase::ExecuteDML(
			"CREATE TABLE JetPackPadComponent (id INTEGER, xDistance REAL, yDistance REAL, warnDistance REAL, "
			"lotBlocker INTEGER, lotWarningVolume INTEGER);");
		CDClientDatabase::ExecuteDML(
			"INSERT INTO JetPackPadComponent VALUES "
			"(1, 0.0, 0.0, 0.0, 14532, 15842), (2, 60.0, 80.0, 22.0, NULL, NULL), "
			"(3, 50.0, 28.0, 15.0, NULL, NULL), (4, 0.0, 0.0, 0.0, 16044, 15842), (5, NULL, NULL, NULL, NULL, NULL);");
		CDClientManager::GetEntriesMutable<CDJetPackPadComponentTable>().clear();
		CDJetPackPadComponentTable::Instance().LoadValuesFromDatabase();
	}
}

TEST(JetPackPadComponentTableTests, TheDistancesAndBlockerLotsAreRead) {
	LoadJetPackPadRows();
	const auto& table = CDJetPackPadComponentTable::Instance();

	const auto* blocker = table.GetByID(1);
	ASSERT_NE(blocker, nullptr);
	EXPECT_EQ(blocker->xDistance, 0.0f);
	EXPECT_EQ(blocker->yDistance, 0.0f);
	EXPECT_EQ(blocker->warnDistance, 0.0f);
	EXPECT_EQ(blocker->lotBlocker, 14532);
	EXPECT_EQ(blocker->lotWarningVolume, 15842);

	const auto* distance = table.GetByID(2);
	ASSERT_NE(distance, nullptr);
	EXPECT_EQ(distance->xDistance, 60.0f);
	EXPECT_EQ(distance->yDistance, 80.0f);
	EXPECT_EQ(distance->warnDistance, 22.0f);
	EXPECT_EQ(distance->lotBlocker, LOT_NULL);
	EXPECT_EQ(distance->lotWarningVolume, LOT_NULL);

	EXPECT_EQ(table.GetByID(3)->yDistance, 28.0f);
	EXPECT_EQ(table.GetByID(4)->lotBlocker, 16044);
	EXPECT_EQ(table.GetByID(6), nullptr);
	CDClientManager::GetEntriesMutable<CDJetPackPadComponentTable>().clear();
}

// An empty column keeps the client's default: no limits, a 15 warning distance and no blocker
TEST(JetPackPadComponentTableTests, AnEmptyColumnKeepsTheClientsDefault) {
	LoadJetPackPadRows();
	const auto* row = CDJetPackPadComponentTable::Instance().GetByID(5);
	ASSERT_NE(row, nullptr);
	EXPECT_EQ(row->xDistance, 0.0f);
	EXPECT_EQ(row->yDistance, 0.0f);
	EXPECT_EQ(row->warnDistance, 15.0f);
	EXPECT_EQ(row->lotBlocker, LOT_NULL);
	EXPECT_EQ(row->lotWarningVolume, LOT_NULL);
	CDClientManager::GetEntriesMutable<CDJetPackPadComponentTable>().clear();
}

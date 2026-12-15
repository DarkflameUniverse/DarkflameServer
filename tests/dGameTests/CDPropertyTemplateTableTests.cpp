#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDPropertyTemplateTable.h"

#include <gtest/gtest.h>

// The PropertyTemplate columns the server sends in a property's data, read from the client's database
class CDPropertyTemplateTableTests : public ::testing::Test {
protected:
	void SetUp() override {
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML(
			"CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER, vendorMapID INTEGER, spawnName TEXT, type INTEGER, "
			"sizecode INTEGER, minimumPrice INTEGER, rentDuration INTEGER, path TEXT, cloneLimit INTEGER, durationType INTEGER, "
			"achievementRequired INTEGER, zoneX REAL, zoneY REAL, zoneZ REAL, maxBuildHeight REAL, localize INTEGER, "
			"reputationPerMinute INTEGER, locStatus INTEGER, gate_version TEXT);");
		// a property world, a Headspace and an entire-zone test template
		CDClientDatabase::ExecuteDML(
			"INSERT INTO PropertyTemplate (id, mapID, vendorMapID, spawnName, type, sizecode, zoneX, zoneY, zoneZ, maxBuildHeight, "
			"cloneLimit, achievementRequired, minimumPrice, rentDuration, durationType) VALUES "
			"(25218, 1150, 1100, 'AGSmallProperty', 0, 0, 548.0, 406.0, 178.0, 128.0, 999, 0, 1, 1, 0), "
			"(25302, 345, 334, 'homespace', 3, 2, 0.0, 0.0, 0.0, 16.0, 10, 5, 1000, 1, 6), "
			"(25232, 36, 0, '6', 0, 1, 0.0, 0.0, 0.0, 16.0, 10, 0, 10000, 7, 1);");
		CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().clear();
		CDPropertyTemplateTable::Instance().LoadValuesFromDatabase();
	}

	void TearDown() override {
		CDClientManager::GetEntriesMutable<CDPropertyTemplateTable>().clear();
	}
};

TEST_F(CDPropertyTemplateTableTests, TheTypeAndSizeCodeAreRead) {
	auto& table = CDPropertyTemplateTable::Instance();

	const auto property = table.GetByMapID(1150);
	EXPECT_EQ(property.id, 25218u);
	EXPECT_EQ(property.type, 0u);
	EXPECT_EQ(property.sizecode, 0u);
	EXPECT_EQ(property.maxBuildHeight, 128.0f);

	const auto headspace = table.GetByMapID(345);
	EXPECT_EQ(headspace.id, 25302u);
	EXPECT_EQ(headspace.vendorMapID, 334u);
	EXPECT_EQ(headspace.spawnName, "homespace");
	EXPECT_EQ(headspace.type, 3u);
	EXPECT_EQ(headspace.sizecode, 2u);
	EXPECT_EQ(headspace.maxBuildHeight, 16.0f);

	EXPECT_EQ(table.GetByMapID(36).sizecode, 1u);
}

// The clone limit (server only), builder achievement and rent columns
TEST_F(CDPropertyTemplateTableTests, TheCloneLimitAchievementAndRentAreRead) {
	auto& table = CDPropertyTemplateTable::Instance();
	const auto property = table.GetByMapID(1150);
	EXPECT_EQ(property.cloneLimit, 999u);
	EXPECT_EQ(property.achievementRequired, 0u);
	const auto headspace = table.GetByMapID(345);
	EXPECT_EQ(headspace.cloneLimit, 10u);
	EXPECT_EQ(headspace.achievementRequired, 5u);
	EXPECT_EQ(headspace.minimumPrice, 1000);
	EXPECT_EQ(headspace.rentDuration, 1);
	EXPECT_EQ(headspace.durationType, 6);
}

// A world with no row gets the empty template: type 0 (premiere) and size code 0 (the boundary path)
TEST_F(CDPropertyTemplateTableTests, AWorldWithNoRowHasTheDefaults) {
	const auto none = CDPropertyTemplateTable::Instance().GetByMapID(1000);
	EXPECT_EQ(none.id, 0u);
	EXPECT_EQ(none.type, 0u);
	EXPECT_EQ(none.sizecode, 0u);
}

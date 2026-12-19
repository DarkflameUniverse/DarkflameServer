#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDChoiceBuildComponentTable.h"

#include <vector>

// The stock rows write the selections with and without spaces after the commas
TEST(ChoiceBuildSelectionsTest, ParsesTheStockRows) {
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("5846,5847,5848,5845"), (std::vector<LOT>{ 5846, 5847, 5848, 5845 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("6412, 6413, 8568"), (std::vector<LOT>{ 6412, 6413, 8568 }));
}

TEST(ChoiceBuildSelectionsTest, SkipsWhatDoesNotParse) {
	EXPECT_TRUE(CDChoiceBuildComponentTable::ParseSelections("").empty());
	EXPECT_TRUE(CDChoiceBuildComponentTable::ParseSelections(" , ,").empty());
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("7003,,x,7004"), (std::vector<LOT>{ 7003, 7004 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("\t7003 ,7004\t"), (std::vector<LOT>{ 7003, 7004 }));
}

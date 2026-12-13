// The choice build: its ChoiceBuildComponent row and what a player using it does
#include "GameDependencies.h"

#include "CDChoiceBuildComponentTable.h"

#include <gtest/gtest.h>
#include <vector>

// The selections are LOTs split on ',' ';' or ':', in order; the stock rows write them with and without spaces
TEST(ChoiceBuildSelections, ParsesTheStockRows) {
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("5846,5847,5848,5845"), (std::vector<LOT>{ 5846, 5847, 5848, 5845 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("6412, 6413, 8568"), (std::vector<LOT>{ 6412, 6413, 8568 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("1;2:3"), (std::vector<LOT>{ 1, 2, 3 }));
	EXPECT_TRUE(CDChoiceBuildComponentTable::ParseSelections("").empty());
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("7003,,x,7004"), (std::vector<LOT>{ 7003, 7004 }));
}

#include "PropertyTemplateRules.h"

#include <gtest/gtest.h>

TEST(PropertyTemplateRulesTests, OnlyTypeThreeIsAHeadspace) {
	EXPECT_FALSE(PropertyTemplateRules::IsHeadspace(0));
	EXPECT_FALSE(PropertyTemplateRules::IsHeadspace(1));
	EXPECT_FALSE(PropertyTemplateRules::IsHeadspace(2));
	EXPECT_TRUE(PropertyTemplateRules::IsHeadspace(3));
}

TEST(PropertyTemplateRulesTests, OnlySizeCodeOneIsTheEntireZone) {
	EXPECT_FALSE(PropertyTemplateRules::IsEntireZone(0));
	EXPECT_TRUE(PropertyTemplateRules::IsEntireZone(1));
	EXPECT_FALSE(PropertyTemplateRules::IsEntireZone(2));
}

// achievementRequired 1-10 picks a builder achievement; 0 and anything else ask for none
TEST(PropertyTemplateRulesTests, TheAchievementIndexPicksABuilderMission) {
	EXPECT_FALSE(PropertyTemplateRules::AchievementMission(0));
	EXPECT_FALSE(PropertyTemplateRules::AchievementMission(11));
	const std::vector<uint32_t> expected{ 268, 270, 271, 272, 273, 274, 275, 276, 278, 279 };
	for (uint32_t index = 1; index <= 10; index++) EXPECT_EQ(PropertyTemplateRules::AchievementMission(index), expected[index - 1]);
}

// A level's property path is compared with its PropertyTemplate row field by field, as far as its version has them
TEST(PropertyTemplateRulesTests, PathMismatchesAreNamed) {
	PropertyPath path{};
	path.pathType = PropertyPathType::Path;
	path.price = 500;
	path.rentalTime = 1;
	path.type = PropertyType::Premiere;
	path.cloneLimit = 10;
	path.rentalPeriod = PropertyRentalPeriod::Months;
	path.achievementRequired = PropertyAchievmentRequired::None;
	path.playerZoneCoords = NiPoint3(548.0f, 406.0f, 178.0f);
	path.maxBuildHeight = 128.0f;
	PropertyTemplateRules::TemplateValues row{ 0, 0, 500, 1, 6, 10, 0, 548.0f, 406.0f, 178.0f, 128.0f };
	EXPECT_TRUE(PropertyTemplateRules::Mismatches(path, 8, row).empty());

	row.minimumPrice = 1000;
	row.cloneLimit = 999;
	row.maxBuildHeight = 256.0f;
	row.zoneY = 0.0f;
	EXPECT_EQ(PropertyTemplateRules::Mismatches(path, 8, row), (std::vector<std::string>{ "price", "clone limit", "player zone position", "max build height" }));
	// A version 5 path has no clone limit, position or height to compare
	EXPECT_EQ(PropertyTemplateRules::Mismatches(path, 5, row), (std::vector<std::string>{ "price" }));
}

// The reputation multiplier comes from the first property path, 1 without one or before path version 7
TEST(PropertyTemplateRulesTests, PathReputationMultiplier) {
	std::vector<Path> paths(2);
	EXPECT_EQ(PropertyTemplateRules::PathReputationMultiplier(paths), 1.0f);
	paths[1].pathType = PathType::Property;
	paths[1].pathVersion = 6;
	paths[1].property.repMultiplier = 10.0f;
	EXPECT_EQ(PropertyTemplateRules::PathReputationMultiplier(paths), 1.0f);
	paths[1].pathVersion = 8;
	EXPECT_EQ(PropertyTemplateRules::PathReputationMultiplier(paths), 10.0f);
}

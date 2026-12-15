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

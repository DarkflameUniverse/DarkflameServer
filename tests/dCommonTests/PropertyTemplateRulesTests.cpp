#include "PropertyTemplateRules.h"

#include <gtest/gtest.h>

// A property's size code is its template's; a Headspace (type 3) is the entire zone whatever its row says
TEST(PropertyTemplateRulesTests, TheSizeCodeIsTheTemplatesButAHeadspaceIsTheEntireZone) {
	// premiere properties: the boundary path, or the test templates' entire zone
	EXPECT_EQ(PropertyTemplateRules::SizeCode(0, 0), 0u);
	EXPECT_EQ(PropertyTemplateRules::SizeCode(0, 1), 1u);
	EXPECT_EQ(PropertyTemplateRules::SizeCode(0, 2), 2u);
	// a Headspace: the generated rectangle of its row, or any other, is the entire zone
	EXPECT_EQ(PropertyTemplateRules::SizeCode(3, 2), 1u);
	EXPECT_EQ(PropertyTemplateRules::SizeCode(3, 0), 1u);
}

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

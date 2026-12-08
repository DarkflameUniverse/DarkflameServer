#include <gtest/gtest.h>

#include "RescueLocation.h"

// An offline rescue used to rewrite only lwid, leaving lzid (and lnzid, lzcs) of the old zone: a save with two
// different locations, which Character::Load then merges into the old instance and clone of the new zone id.
TEST(RescueLocationTests, RewritesTheWholeLocationBlock) {
	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse("<obj><char lzid=\"17179871184\" lzcs=\"123\" lnzid=\"2000\" lwid=\"2000\" lzx=\"5\" lzy=\"6\" lzz=\"7\" "
		"lzrx=\"1\" lzry=\"1\" lzrz=\"1\" lzrw=\"0\" tscene=\"old\"/></obj>"), tinyxml2::XML_SUCCESS);
	auto* charEl = doc.FirstChildElement("obj")->FirstChildElement("char");

	RescueLocation::Apply(*charEl, 2100, "spawn");

	const uint64_t lzid = charEl->Unsigned64Attribute("lzid");
	EXPECT_EQ(lzid & 0xFFFF, 2100u);
	EXPECT_EQ((lzid >> 16) & 0xFFFF, 0u);
	EXPECT_EQ(lzid >> 32, 0u);
	EXPECT_EQ(charEl->UnsignedAttribute("lwid"), 2100u);
	EXPECT_EQ(charEl->UnsignedAttribute("lnzid"), 2100u);
	EXPECT_EQ(charEl->FindAttribute("lzcs"), nullptr);
	EXPECT_EQ(charEl->FloatAttribute("lzx"), 0.0f);
	EXPECT_EQ(charEl->FloatAttribute("lzrw"), 1.0f);
	EXPECT_STREQ(charEl->Attribute("tscene"), "spawn");
}

// What Character reads out of the charxml when it is loaded (DoQuickXMLDataParse): read from saves in the live layout
// and from older ones.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "Character.h"
#include "tinyxml2.h"

#include <gtest/gtest.h>
#include <string>

namespace {
	// The parse needs the minifig, the inventory and one bag to get as far as the <char> element
	constexpr const char* Head = R"(<obj v="1"><mf/><inv><items><in t="0"><i l="1" id="1" eq="1"/><i l="2" id="2" eq="0"/><i l="3" id="3" eq="1"/></in></items></inv>)";

	std::string Print(const tinyxml2::XMLDocument& doc) {
		tinyxml2::XMLPrinter printer(nullptr, true);
		doc.Print(&printer);
		return printer.CStr();
	}
}

class CharacterXmlParseTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
	}
	void TearDown() override { TearDownDependencies(); }

	static std::unique_ptr<Character> Load(const std::string& body) {
		auto character = std::make_unique<Character>(1, nullptr);
		character->_setXmlData(std::string(Head) + body + "</obj>");
		character->_doQuickXMLDataParse();
		return character;
	}
};

TEST_F(CharacterXmlParseTests, CharAttributesAreRead) {
	// lzid is clone (30 bits) | instance (16) | map (16); lwid overrides the map the way the backup always did
	const uint64_t lzid = (uint64_t{ 77 } << 32) | (uint64_t{ 5 } << 16) | 1200;
	const auto character = Load("<char cc=\"4242\" gm=\"3\" lzid=\"" + std::to_string(lzid) + "\" lnzid=\"1100\" tscene=\"Spawn\"/>");
	EXPECT_EQ(character->GetCoins(), 4242);
	EXPECT_EQ(character->GetGMLevel(), static_cast<eGameMasterLevel>(3));
	EXPECT_EQ(character->GetZoneID(), 1200u);
	EXPECT_EQ(character->GetZoneInstance(), 5u);
	EXPECT_EQ(character->GetZoneClone(), 77u);
	EXPECT_EQ(character->GetLastNonInstanceZoneID(), 1100u);
	EXPECT_EQ(character->GetTargetScene(), "Spawn");
}

TEST_F(CharacterXmlParseTests, WorldIdBackupOverridesTheMap) {
	const auto character = Load(R"(<char lzid="1200" lwid="1800"/>)");
	EXPECT_EQ(character->GetZoneID(), 1800u);
}

// A save without any zone information leaves the zone at its start values
TEST_F(CharacterXmlParseTests, SaveWithoutZoneAttributes) {
	const auto character = Load(R"(<char cc="9"/>)");
	EXPECT_EQ(character->GetCoins(), 9);
	EXPECT_EQ(character->GetZoneID(), 0u);
	EXPECT_EQ(character->GetLastNonInstanceZoneID(), 0u);
	EXPECT_TRUE(character->GetTargetScene().empty());
}

TEST_F(CharacterXmlParseTests, EquippedItemsAreTheEquippedFlagged) {
	const auto character = Load(R"(<char cc="1"/>)");
	EXPECT_EQ(character->GetEquippedItems(), (std::vector<LOT>{ 1, 3 }));
}

namespace {
	std::unique_ptr<Character> LoadWhole(const std::string& xml) {
		auto character = std::make_unique<Character>(1, nullptr);
		character->_setXmlData(xml);
		character->_doQuickXMLDataParse();
		return character;
	}

	constexpr const char* CharAndFlags = R"(<char cc="77" gm="2" lwid="1200"><ue><e id="115"/></ue></char><flag><f id="0" v="5"/></flag>)";
}

// Each section is read on its own: a save without <mf>, <inv> or the first bag still gives the <char> attributes,
// (the emotes and flags are their components'; the load used to stop at the first missing element)
TEST_F(CharacterXmlParseTests, SaveWithoutMinifigKeepsTheRest) {
	const auto character = LoadWhole(std::string(R"(<obj v="1"><inv><items><in t="0"><i l="1" id="1" eq="1"/></in></items></inv>)") + CharAndFlags + "</obj>");
	EXPECT_EQ(character->GetCoins(), 77);
	EXPECT_EQ(character->GetGMLevel(), static_cast<eGameMasterLevel>(2));
	EXPECT_EQ(character->GetZoneID(), 1200u);
	EXPECT_EQ(character->GetEquippedItems(), (std::vector<LOT>{ 1 }));
}

TEST_F(CharacterXmlParseTests, SaveWithoutInventoryKeepsTheRest) {
	const auto character = LoadWhole(std::string(R"(<obj v="1"><mf hs="9" hc="4"/>)") + CharAndFlags + "</obj>");
	EXPECT_EQ(character->GetHairStyle(), 9u);
	EXPECT_EQ(character->GetHairColor(), 4u);
	EXPECT_EQ(character->GetCoins(), 77);
	EXPECT_EQ(character->GetZoneID(), 1200u);
	EXPECT_TRUE(character->GetEquippedItems().empty());
}

TEST_F(CharacterXmlParseTests, SaveWithoutBagKeepsTheRest) {
	const auto character = LoadWhole(std::string(R"(<obj v="1"><mf hs="9"/><inv><items/></inv>)") + CharAndFlags + "</obj>");
	EXPECT_EQ(character->GetHairStyle(), 9u);
	EXPECT_EQ(character->GetCoins(), 77);

	const auto noItems = LoadWhole(std::string(R"(<obj v="1"><mf hs="9"/><inv/>)") + CharAndFlags + "</obj>");
	EXPECT_EQ(noItems->GetHairStyle(), 9u);
	EXPECT_EQ(noItems->GetCoins(), 77);
}

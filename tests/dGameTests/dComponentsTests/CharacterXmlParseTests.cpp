// What Character reads out of the charxml when it is loaded (DoQuickXMLDataParse), the player flag buckets and the
// respawn checkpoints: read from saves in the live layout and from older ones, and the checkpoints written back.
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

// <flag><f id v/>: bit n of bucket id is flag id * 64 + n
TEST_F(CharacterXmlParseTests, FlagBucketsAreRead) {
	const auto character = Load(R"(<char cc="1"/><flag><f id="0" v="5"/><f id="1" v="1"/></flag>)");
	EXPECT_TRUE(character->GetPlayerFlag(0));
	EXPECT_FALSE(character->GetPlayerFlag(1));
	EXPECT_TRUE(character->GetPlayerFlag(2));
	EXPECT_TRUE(character->GetPlayerFlag(64));
	EXPECT_FALSE(character->GetPlayerFlag(65));
	EXPECT_FALSE(character->GetPlayerFlag(130));
}

// A save with no <flag> has none set
TEST_F(CharacterXmlParseTests, SaveWithoutFlags) {
	const auto character = Load(R"(<char cc="1"/>)");
	EXPECT_FALSE(character->GetPlayerFlag(0));
	EXPECT_FALSE(character->GetPlayerFlag(64));
}

TEST_F(CharacterXmlParseTests, RespawnCheckpointsRoundTrip) {
	auto character = Load(R"(<char cc="1"/><res><r w="1100" x="1.5" y="2.5" z="-3.5"/><r w="1200" x="4" y="5" z="6"/></res>)");
	character->LoadXmlRespawnCheckpoints();
	EXPECT_TRUE(character->HasBeenToWorld(1100));
	EXPECT_TRUE(character->HasBeenToWorld(1200));
	EXPECT_FALSE(character->HasBeenToWorld(1300));
	EXPECT_EQ(character->GetRespawnPoint(1100), NiPoint3(1.5f, 2.5f, -3.5f));

	character->SetRespawnPoint(1300, NiPoint3(7.0f, 8.0f, 9.0f));
	character->SaveXmlRespawnCheckpoints();
	const auto xml = Print(character->GetXMLDoc());
	EXPECT_NE(xml.find(R"(<r w="1100" x="1.5" y="2.5" z="-3.5"/>)"), std::string::npos) << xml;
	EXPECT_NE(xml.find(R"(<r w="1200" x="4" y="5" z="6"/>)"), std::string::npos) << xml;
	EXPECT_NE(xml.find(R"(<r w="1300" x="7" y="8" z="9"/>)"), std::string::npos) << xml;

	// Loading what was written gives the same checkpoints; the list is replaced, not added to
	character->LoadXmlRespawnCheckpoints();
	EXPECT_TRUE(character->HasBeenToWorld(1300));
	EXPECT_EQ(character->GetRespawnPoint(1300), NiPoint3(7.0f, 8.0f, 9.0f));
}

// A save from before respawn points has no <res>: no world was visited, and saving adds the empty element
TEST_F(CharacterXmlParseTests, SaveWithoutCheckpoints) {
	auto character = Load(R"(<char cc="1"/>)");
	character->LoadXmlRespawnCheckpoints();
	EXPECT_FALSE(character->HasBeenToWorld(1100));
	character->SaveXmlRespawnCheckpoints();
	EXPECT_NE(Print(character->GetXMLDoc()).find("<res/>"), std::string::npos);
}

TEST_F(CharacterXmlParseTests, UnlockedEmotesAreRead) {
	const auto character = Load(R"(<char cc="1"><ue><e id="115"/><e id="383"/></ue></char>)");
	EXPECT_EQ(character->GetUnlockedEmotes(), (std::vector<int>{ 115, 383 }));
}

// A flag whose id or value is not a number must not stop the load (it used to throw and take the world down):
// the numeric flags around it still load and the entry is written back as it was read
TEST_F(CharacterXmlParseTests, NonNumericFlagEntryDoesNotThrow) {
	std::unique_ptr<Character> character;
	EXPECT_NO_THROW(character = Load(R"(<char cc="1"/><flag><f id="0" v="5"/><f id="1" v="abc"/><f id="x" v="3"/><f id="2" v="99999999999999999999999"/><f id="3" v="1"/></flag>)"));
	ASSERT_NE(character, nullptr);
	EXPECT_TRUE(character->GetPlayerFlag(0));
	EXPECT_TRUE(character->GetPlayerFlag(2));
	EXPECT_TRUE(character->GetPlayerFlag(192));
	EXPECT_EQ(character->_getRawFlagEntryCount(), 3u);
}

TEST_F(CharacterXmlParseTests, NonNumericFlagEntriesSurviveASave) {
	auto character = Load(R"(<char cc="1"/><flag><f id="0" v="5"/><f id="1" v="abc"/><f id="x" v="3"/><s si="7"/></flag>)");
	character->_saveXmlFlags();
	const auto xml = Print(character->GetXMLDoc());
	EXPECT_NE(xml.find(R"(<f id="0" v="5"/>)"), std::string::npos) << xml;
	EXPECT_NE(xml.find(R"(<f id="1" v="abc"/>)"), std::string::npos) << xml;
	EXPECT_NE(xml.find(R"(<f id="x" v="3"/>)"), std::string::npos) << xml;
	EXPECT_NE(xml.find(R"(<s si="7"/>)"), std::string::npos) << xml;

	// Loading what was written gives the same flags and still keeps the two raw entries; a second save changes nothing
	auto reloaded = std::make_unique<Character>(1, nullptr);
	reloaded->_setXmlData(xml);
	reloaded->_doQuickXMLDataParse();
	EXPECT_TRUE(reloaded->GetPlayerFlag(0));
	EXPECT_EQ(reloaded->_getRawFlagEntryCount(), 2u);
	reloaded->_saveXmlFlags();
	EXPECT_EQ(Print(reloaded->GetXMLDoc()), xml);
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
// the emotes and the flags (the load used to stop at the first missing element)
TEST_F(CharacterXmlParseTests, SaveWithoutMinifigKeepsTheRest) {
	const auto character = LoadWhole(std::string(R"(<obj v="1"><inv><items><in t="0"><i l="1" id="1" eq="1"/></in></items></inv>)") + CharAndFlags + "</obj>");
	EXPECT_EQ(character->GetCoins(), 77);
	EXPECT_EQ(character->GetGMLevel(), static_cast<eGameMasterLevel>(2));
	EXPECT_EQ(character->GetZoneID(), 1200u);
	EXPECT_EQ(character->GetUnlockedEmotes(), (std::vector<int>{ 115 }));
	EXPECT_TRUE(character->GetPlayerFlag(0));
	EXPECT_EQ(character->GetEquippedItems(), (std::vector<LOT>{ 1 }));
}

TEST_F(CharacterXmlParseTests, SaveWithoutInventoryKeepsTheRest) {
	const auto character = LoadWhole(std::string(R"(<obj v="1"><mf hs="9" hc="4"/>)") + CharAndFlags + "</obj>");
	EXPECT_EQ(character->GetHairStyle(), 9u);
	EXPECT_EQ(character->GetHairColor(), 4u);
	EXPECT_EQ(character->GetCoins(), 77);
	EXPECT_EQ(character->GetZoneID(), 1200u);
	EXPECT_EQ(character->GetUnlockedEmotes(), (std::vector<int>{ 115 }));
	EXPECT_TRUE(character->GetPlayerFlag(0));
	EXPECT_TRUE(character->GetEquippedItems().empty());
}

TEST_F(CharacterXmlParseTests, SaveWithoutBagKeepsTheRest) {
	const auto character = LoadWhole(std::string(R"(<obj v="1"><mf hs="9"/><inv><items/></inv>)") + CharAndFlags + "</obj>");
	EXPECT_EQ(character->GetHairStyle(), 9u);
	EXPECT_EQ(character->GetCoins(), 77);
	EXPECT_TRUE(character->GetPlayerFlag(0));

	const auto noItems = LoadWhole(std::string(R"(<obj v="1"><mf hs="9"/><inv/>)") + CharAndFlags + "</obj>");
	EXPECT_EQ(noItems->GetHairStyle(), 9u);
	EXPECT_EQ(noItems->GetCoins(), 77);
}

// What was read from a save with a missing section is written back unchanged
TEST_F(CharacterXmlParseTests, FlagsOfASaveWithMissingSectionsRoundTrip) {
	auto character = LoadWhole(std::string(R"(<obj v="1">)") + CharAndFlags + "</obj>");
	character->_saveXmlFlags();
	const auto xml = Print(character->GetXMLDoc());
	EXPECT_NE(xml.find(R"(<f id="0" v="5"/>)"), std::string::npos) << xml;
}

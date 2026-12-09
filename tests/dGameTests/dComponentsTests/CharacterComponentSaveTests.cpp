// The <char> attributes of the charxml that the character component saves and had no test for: visited levels, claim
// codes, the last rocket, the statistics and the pending landing; written, read back, and read from older saves.
#include "GameDependencies.h"

#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "tinyxml2.h"

#include <gtest/gtest.h>
#include <set>
#include <string>
#include <utility>

namespace {
	void Parse(tinyxml2::XMLDocument& doc, const std::string& xml) {
		ASSERT_EQ(doc.Parse(xml.c_str()), tinyxml2::XML_SUCCESS);
	}

	const tinyxml2::XMLElement* Char(const tinyxml2::XMLDocument& doc) {
		return doc.FirstChildElement("obj")->FirstChildElement("char");
	}

	std::set<std::pair<int, int>> Visited(const tinyxml2::XMLDocument& doc) {
		std::set<std::pair<int, int>> visited;
		const auto* const vl = Char(doc)->FirstChildElement("vl");
		if (!vl) return visited;
		for (const auto* l = vl->FirstChildElement("l"); l; l = l->NextSiblingElement("l")) visited.insert({ l->IntAttribute("id"), l->IntAttribute("cid") });
		return visited;
	}
}

class CharacterComponentSaveTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(CharacterComponentSaveTests, VisitedLevelsRoundTrip) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><mf/><char><vl><l id="1100" cid="0"/><l id="1150" cid="5"/></vl></char></obj>)");
	Character character(1, nullptr);
	Entity player(80, info);
	auto* const component = player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS);
	component->LoadFromSaveData(doc);
	component->WriteSaveData(doc);
	EXPECT_EQ(Visited(doc), (std::set<std::pair<int, int>>{ { 1100, 0 }, { 1150, 5 } }));
}

// A save from before the list existed gains an empty one
TEST_F(CharacterComponentSaveTests, SaveWithoutVisitedLevelsGainsAnEmptyList) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><mf/><char cc="1"/></obj>)");
	Character character(1, nullptr);
	Entity player(81, info);
	auto* const component = player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS);
	component->LoadFromSaveData(doc);
	component->WriteSaveData(doc);
	ASSERT_NE(Char(doc)->FirstChildElement("vl"), nullptr);
	EXPECT_TRUE(Visited(doc).empty());
}

TEST_F(CharacterComponentSaveTests, LastRocketRoundTrips) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><mf/><char lrid="1152921509279923587" lcbp="0:1:4719+1:4720"/></obj>)");
	Character character(1, nullptr);
	Entity player(82, info);
	auto* const component = player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS);
	component->LoadFromSaveData(doc);
	EXPECT_EQ(component->GetLastRocketItemID(), 1152921509279923587LL);
	EXPECT_EQ(component->GetLastRocketConfig(), u"0:1:4719+1:4720");
	component->WriteSaveData(doc);
	EXPECT_STREQ(Char(doc)->Attribute("lrid"), "1152921509279923587");
	EXPECT_STREQ(Char(doc)->Attribute("lcbp"), "0:1:4719+1:4720");

	// A rocket config that was cleared is removed from the save
	component->SetLastRocketConfig(u"");
	component->WriteSaveData(doc);
	EXPECT_EQ(Char(doc)->Attribute("lcbp"), nullptr);
}

// A save without a rocket loads none and writes lrid 0 and no config
TEST_F(CharacterComponentSaveTests, SaveWithoutARocket) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><mf/><char cc="1"/></obj>)");
	Character character(1, nullptr);
	Entity player(83, info);
	auto* const component = player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS);
	component->LoadFromSaveData(doc);
	EXPECT_TRUE(component->GetLastRocketConfig().empty());
	component->WriteSaveData(doc);
	EXPECT_EQ(Char(doc)->Int64Attribute("lrid", -1), 0);
	EXPECT_EQ(Char(doc)->Attribute("lcbp"), nullptr);
}

// A save with no reputation, statistics or zone statistics loads zeros and writes them
TEST_F(CharacterComponentSaveTests, SaveWithoutStatisticsLoadsEmpty) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><mf/><char cc="1"/></obj>)");
	Character character(1, nullptr);
	Entity player(84, info);
	auto* const component = player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS);
	component->LoadFromSaveData(doc);
	EXPECT_EQ(component->GetReputation(), 0);
	EXPECT_TRUE(component->GetZoneStatistics().empty());
	component->WriteSaveData(doc);
	EXPECT_STREQ(Char(doc)->Attribute("rpt"), "0");
	EXPECT_NE(Char(doc)->Attribute("stt"), nullptr);
	EXPECT_NE(Char(doc)->FirstChildElement("zs"), nullptr);
	EXPECT_EQ(Char(doc)->FirstChildElement("zs")->FirstChildElement("s"), nullptr);
}

// The statistics of each zone and the reputation come back as saved
TEST_F(CharacterComponentSaveTests, ZoneStatisticsRoundTrip) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><mf/><char rpt="42"><zs><s map="1000" ac="1" bc="2" cc="3" es="4" qbc="5"/><s map="1200" ac="6" bc="7" cc="8" es="9" qbc="10"/></zs></char></obj>)");
	Character character(1, nullptr);
	Entity player(85, info);
	auto* const component = player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS);
	component->LoadFromSaveData(doc);
	EXPECT_EQ(component->GetReputation(), 42);
	ASSERT_EQ(component->GetZoneStatistics().size(), 2u);
	component->WriteSaveData(doc);
	EXPECT_STREQ(Char(doc)->Attribute("rpt"), "42");
	const auto* s = Char(doc)->FirstChildElement("zs")->FirstChildElement("s");
	ASSERT_NE(s, nullptr);
	std::set<std::pair<int, int>> seen;
	for (; s; s = s->NextSiblingElement("s")) seen.insert({ s->IntAttribute("map"), s->IntAttribute("qbc") });
	EXPECT_EQ(seen, (std::set<std::pair<int, int>>{ { 1000, 5 }, { 1200, 10 } }));
}

// The pending landing is spent by a load: the next save leaves it out
TEST_F(CharacterComponentSaveTests, PendingLandingIsSpentByTheLoad) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><mf/><char lpnd="1" lcbp="0:1:4719"/></obj>)");
	Character character(1, nullptr);
	Entity player(86, info);
	auto* const component = player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS);
	component->LoadFromSaveData(doc);
	component->WriteSaveData(doc);
	EXPECT_EQ(Char(doc)->Attribute("lpnd"), nullptr);
}

// A zone statistic without its map is read as map 0, what a fresh entry has (it was read uninitialised); the counts it
// has are kept and written under that map
TEST_F(CharacterComponentSaveTests, ZoneStatisticWithoutMapTakesTheDefault) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><mf/><char rpt="1"><zs><s ac="3" cc="4" es="5" qbc="6"/><s map="1200" ac="7"/></zs></char></obj>)");
	Character character(1, nullptr);
	Entity player(87, info);
	auto* const component = player.AddComponent<CharacterComponent>(-1, &character, UNASSIGNED_SYSTEM_ADDRESS);
	{
		// The pattern goes on the stack right before the load, so an unread map shows
		volatile unsigned char scratch[4096];
		for (auto& byte : scratch) byte = 0xAB;
	}
	component->LoadFromSaveData(doc);
	ASSERT_EQ(component->GetZoneStatistics().size(), 2u);
	ASSERT_TRUE(component->GetZoneStatistics().contains(0));
	EXPECT_EQ(component->GetZoneStatistics().at(0).m_AchievementsCollected, 3u);
	EXPECT_EQ(component->GetZoneStatistics().at(0).m_QuickBuildsCompleted, 6u);
	EXPECT_TRUE(component->GetZoneStatistics().contains(1200));

	component->WriteSaveData(doc);
	std::set<std::pair<int, int>> seen;
	for (const auto* s = Char(doc)->FirstChildElement("zs")->FirstChildElement("s"); s; s = s->NextSiblingElement("s")) seen.insert({ s->IntAttribute("map", -1), s->IntAttribute("ac") });
	EXPECT_EQ(seen, (std::set<std::pair<int, int>>{ { 0, 3 }, { 1200, 7 } }));
}

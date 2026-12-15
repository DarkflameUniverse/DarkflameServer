#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Character.h"
#include "Entity.h"
#include "LDFFormat.h"
#include "tinyxml2.h"

#include <gtest/gtest.h>

namespace {
	std::string Print(const tinyxml2::XMLDocument& doc) {
		tinyxml2::XMLPrinter printer(nullptr, true);
		doc.Print(&printer);
		return printer.CStr();
	}
}

// The values a match kept for its map go with the player in the save (<mtch>) and become the player's stored config
// "matching.<key>" when the player loads into that map.
class MatchingConfigTests : public GameDependenciesTest {
protected:
	static constexpr LWOMAPID RACE_MAP = 1203;
	std::unique_ptr<Character> character;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		character = Load("<obj v=\"1\"><char cc=\"1\"/></obj>");
	}

	void TearDown() override {
		character.reset();
		TearDownDependencies();
	}

	static std::unique_ptr<Character> Load(const std::string& xml) {
		auto loaded = std::make_unique<Character>(1, nullptr);
		loaded->_setXmlData(xml);
		loaded->_doQuickXMLDataParse();
		return loaded;
	}
};

TEST_F(MatchingConfigTests, MatchingConfigRoundTripsThroughTheSave) {
	LwoNameValue config;
	config.Insert<std::string>(u"droppedItem", "1152921504606847100");
	config.Insert<int32_t>(u"points", 3);
	character->SetMatchingConfig(RACE_MAP, config);
	const auto saved = Print(character->GetXMLDoc());
	EXPECT_NE(saved.find("<mtch m=\"1203\">"), std::string::npos) << saved;

	const auto reloaded = Load(saved);
	const auto taken = reloaded->TakeMatchingConfig(RACE_MAP);
	ASSERT_EQ(taken.values.size(), 2u);
	EXPECT_EQ(taken.values.at(u"droppedItem")->GetString(), "droppedItem=13:1152921504606847100");
	EXPECT_EQ(taken.values.at(u"points")->GetString(), "points=1:3");
	// Taken once: the save no longer has it
	EXPECT_TRUE(reloaded->TakeMatchingConfig(RACE_MAP).values.empty());
	EXPECT_EQ(Print(reloaded->GetXMLDoc()).find("mtch"), std::string::npos);
}

TEST_F(MatchingConfigTests, MatchingConfigOfAnotherMapIsDropped) {
	LwoNameValue config;
	config.Insert<std::string>(u"droppedItem", "5");
	character->SetMatchingConfig(RACE_MAP, config);
	EXPECT_TRUE(character->TakeMatchingConfig(1100).values.empty());
	EXPECT_TRUE(character->TakeMatchingConfig(RACE_MAP).values.empty());
}

TEST_F(MatchingConfigTests, EmptyMatchingConfigSavesNothing) {
	LwoNameValue config;
	config.Insert<std::string>(u"droppedItem", "5");
	character->SetMatchingConfig(RACE_MAP, config);
	character->SetMatchingConfig(RACE_MAP, LwoNameValue{});
	EXPECT_EQ(Print(character->GetXMLDoc()).find("mtch"), std::string::npos);
}

TEST_F(MatchingConfigTests, MatchingValuesBecomeStoredConfig) {
	Entity player(0x1000000000000001LL, info);
	LwoNameValue config;
	config.Insert<std::string>(u"droppedItem", "1152921504606847100");
	player.ApplyMatchingConfig(config);
	const auto& stored = player.GetStoredConfig().values;
	ASSERT_TRUE(stored.contains(u"matching.droppedItem"));
	EXPECT_EQ(stored.at(u"matching.droppedItem")->GetString(), "matching.droppedItem=13:1152921504606847100");
}

// The charxml elements <dest>, <lvl> and the position attributes of <char>: written, read back, and read from saves
// that lack them.
#include "GameDependencies.h"

#include "Character.h"
#include "ControllablePhysicsComponent.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "LevelProgressionComponent.h"
#include "dServer.h"
#include "tinyxml2.h"

#include <gtest/gtest.h>
#include <string>

namespace {
	std::string Print(const tinyxml2::XMLDocument& doc) {
		tinyxml2::XMLPrinter printer(nullptr, true);
		doc.Print(&printer);
		return printer.CStr();
	}

	void Parse(tinyxml2::XMLDocument& doc, const std::string& xml) {
		ASSERT_EQ(doc.Parse(xml.c_str()), tinyxml2::XML_SUCCESS);
	}
}

class ComponentSaveDataTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		Game::zoneManager->LoadZone(LWOZONEID(1800, 2, 0));
		static_cast<dServerMock*>(Game::server)->SetZoneId(1800);
	}
	void TearDown() override { TearDownDependencies(); }
};

// <dest hc hm ic im ac am>: the six stat attributes are all read
TEST_F(ComponentSaveDataTests, DestroyableReadsEveryStat) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><dest hc="7" hm="9" ic="3" im="11" ac="2" am="5"/></obj>)");
	Entity player(300, info);
	auto* const destroyable = player.AddComponent<DestroyableComponent>(-1);
	destroyable->LoadFromSaveData(doc);
	EXPECT_EQ(destroyable->GetHealth(), 7);
	EXPECT_EQ(destroyable->GetMaxHealth(), 9.0f);
	EXPECT_EQ(destroyable->GetImagination(), 3);
	EXPECT_EQ(destroyable->GetMaxImagination(), 11.0f);
	EXPECT_EQ(destroyable->GetArmor(), 2);
	EXPECT_EQ(destroyable->GetMaxArmor(), 5.0f);
}

// A save with no <dest> leaves the component as it was
TEST_F(ComponentSaveDataTests, DestroyableWithoutTheElementIsUnchanged) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj v="1"><char cc="5"/></obj>)");
	Entity player(301, info);
	auto* const destroyable = player.AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxHealth(4.0f);
	destroyable->SetHealth(4);
	destroyable->LoadFromSaveData(doc);
	EXPECT_EQ(destroyable->GetHealth(), 4);
	EXPECT_EQ(destroyable->GetMaxHealth(), 4.0f);
	destroyable->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><char cc="5"/></obj>)");
}

// An attribute missing from the save keeps the value the component had
TEST_F(ComponentSaveDataTests, DestroyableMissingAttributesKeepTheirValues) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><dest hc="6" hm="8"/></obj>)");
	Entity player(302, info);
	auto* const destroyable = player.AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxImagination(12.0f);
	destroyable->SetMaxArmor(3.0f);
	destroyable->LoadFromSaveData(doc);
	EXPECT_EQ(destroyable->GetHealth(), 6);
	EXPECT_EQ(destroyable->GetMaxHealth(), 8.0f);
	EXPECT_EQ(destroyable->GetMaxImagination(), 12.0f);
	EXPECT_EQ(destroyable->GetMaxArmor(), 3.0f);
}

// What is written reads back the same, over an element that had other attributes
TEST_F(ComponentSaveDataTests, DestroyableRoundTrips) {
	Entity player(303, info);
	auto* const destroyable = player.AddComponent<DestroyableComponent>(-1);
	destroyable->SetMaxHealth(20.0f);
	destroyable->SetHealth(13);
	destroyable->SetMaxImagination(15.0f);
	destroyable->SetImagination(6);
	destroyable->SetMaxArmor(7.0f);
	destroyable->SetArmor(1);

	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><dest d="0"/></obj>)");
	destroyable->WriteSaveData(doc);
	const auto* const dest = doc.FirstChildElement("obj")->FirstChildElement("dest");
	EXPECT_EQ(dest->IntAttribute("hc"), 13);
	EXPECT_EQ(dest->FloatAttribute("hm"), 20.0f);
	EXPECT_EQ(dest->IntAttribute("ic"), 6);
	EXPECT_EQ(dest->FloatAttribute("im"), 15.0f);
	EXPECT_EQ(dest->IntAttribute("ac"), 1);
	EXPECT_EQ(dest->FloatAttribute("am"), 7.0f);
	EXPECT_EQ(dest->IntAttribute("d", -1), 0) << "attributes the component does not own stay";

	Entity next(304, info);
	auto* const loaded = next.AddComponent<DestroyableComponent>(-1);
	loaded->LoadFromSaveData(doc);
	EXPECT_EQ(loaded->GetHealth(), 13);
	EXPECT_EQ(loaded->GetMaxHealth(), 20.0f);
	EXPECT_EQ(loaded->GetImagination(), 6);
	EXPECT_EQ(loaded->GetMaxImagination(), 15.0f);
	EXPECT_EQ(loaded->GetArmor(), 1);
	EXPECT_EQ(loaded->GetMaxArmor(), 7.0f);
}

// <lvl l sb cv>
TEST_F(ComponentSaveDataTests, LevelProgressionReadsEveryAttribute) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><lvl l="12" sb="700" cv="3"/></obj>)");
	Entity player(305, info);
	auto* const level = player.AddComponent<LevelProgressionComponent>(-1);
	level->LoadFromSaveData(doc);
	EXPECT_EQ(level->GetLevel(), 12u);
	EXPECT_EQ(level->GetSpeedBase(), 700u);
	EXPECT_EQ(level->GetCharacterVersion(), static_cast<eCharacterVersion>(3));
}

// A save with no <lvl> leaves the component as it was and is left as it was
TEST_F(ComponentSaveDataTests, LevelProgressionWithoutTheElementIsUnchanged) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj v="1"/>)");
	Entity player(306, info);
	auto* const level = player.AddComponent<LevelProgressionComponent>(-1);
	level->SetLevel(5);
	level->LoadFromSaveData(doc);
	EXPECT_EQ(level->GetLevel(), 5u);
	level->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"/>)");
}

// A save without cv (written before character versions): the component keeps the version it starts with
TEST_F(ComponentSaveDataTests, LevelProgressionOldSaveKeepsTheStartVersion) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><lvl l="4" sb="500"/></obj>)");
	Entity player(307, info);
	auto* const level = player.AddComponent<LevelProgressionComponent>(-1);
	const auto startVersion = level->GetCharacterVersion();
	level->LoadFromSaveData(doc);
	EXPECT_EQ(level->GetLevel(), 4u);
	EXPECT_EQ(level->GetCharacterVersion(), startVersion);
}

TEST_F(ComponentSaveDataTests, LevelProgressionRoundTrips) {
	Entity player(308, info);
	auto* const level = player.AddComponent<LevelProgressionComponent>(-1);
	level->SetLevel(21);
	level->SetSpeedBase(650);
	level->SetCharacterVersion(eCharacterVersion::SPEED_BASE);
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><lvl/></obj>)");
	level->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj><lvl l="21" sb="650" cv="4"/></obj>)");

	Entity next(309, info);
	auto* const loaded = next.AddComponent<LevelProgressionComponent>(-1);
	loaded->LoadFromSaveData(doc);
	EXPECT_EQ(loaded->GetLevel(), 21u);
	EXPECT_EQ(loaded->GetSpeedBase(), 650u);
	EXPECT_EQ(loaded->GetCharacterVersion(), eCharacterVersion::SPEED_BASE);
}

// <char lzx lzy lzz lzrx lzry lzrz lzrw> in a world that saves the location
TEST_F(ComponentSaveDataTests, ControllablePhysicsWritesTheLocation) {
	Entity player(310, info);
	auto* const physics = player.AddComponent<ControllablePhysicsComponent>(-1);
	physics->SetPosition(NiPoint3(1.5f, 2.5f, -3.5f));
	physics->SetRotation(NiQuaternion(0.5f, 0.25f, 0.125f, 0.0625f));

	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><char cc="5"/></obj>)");
	physics->WriteSaveData(doc);
	const auto* const character = doc.FirstChildElement("obj")->FirstChildElement("char");
	EXPECT_EQ(character->IntAttribute("cc"), 5);
	EXPECT_EQ(character->FloatAttribute("lzx"), 1.5f);
	EXPECT_EQ(character->FloatAttribute("lzy"), 2.5f);
	EXPECT_EQ(character->FloatAttribute("lzz"), -3.5f);
	EXPECT_EQ(character->FloatAttribute("lzrx"), 0.25f);
	EXPECT_EQ(character->FloatAttribute("lzry"), 0.125f);
	EXPECT_EQ(character->FloatAttribute("lzrz"), 0.0625f);
	EXPECT_EQ(character->FloatAttribute("lzrw"), 0.5f);
}

// An activity's own instance never saves where the character is
TEST_F(ComponentSaveDataTests, ControllablePhysicsDoesNotWriteInAnActivityInstance) {
	Game::zoneManager->LoadZone(LWOZONEID(2100, 6, 1065234592));
	Entity player(311, info);
	auto* const physics = player.AddComponent<ControllablePhysicsComponent>(-1);
	physics->SetPosition(NiPoint3(9.0f, 9.0f, 9.0f));
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><char lzx="1" lzy="2" lzz="3"/></obj>)");
	physics->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj><char lzx="1" lzy="2" lzz="3"/></obj>)");
}

// A save with no <char> is left as it was
TEST_F(ComponentSaveDataTests, ControllablePhysicsWithoutTheElementIsUnchanged) {
	Entity player(312, info);
	auto* const physics = player.AddComponent<ControllablePhysicsComponent>(-1);
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj v="1"/>)");
	physics->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"/>)");
}

// The saved position and rotation come back on loading the save, in the zone the character was in
TEST_F(ComponentSaveDataTests, ControllablePhysicsReadsTheLocation) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><mf/><inv><items><in t="0"/></items></inv><char lzx="1.5" lzy="2.5" lzz="-3.5" lzrx="0.25" lzry="0.125" lzrz="0.0625" lzrw="0.5" lwid="1800" lzid="1800"/></obj>)");
	Entity player(313, info);
	Character character(313, nullptr);
	player.SetCharacter(&character);
	character.SetEntity(&player);
	character._setXmlData(Print(doc));
	character._doQuickXMLDataParse();
	auto* const physics = player.AddComponent<ControllablePhysicsComponent>(-1);
	physics->LoadFromSaveData(character.GetXMLDoc());
	EXPECT_EQ(physics->GetPosition(), NiPoint3(1.5f, 2.5f, -3.5f));
	EXPECT_EQ(physics->GetRotation(), NiQuaternion(0.5f, 0.25f, 0.125f, 0.0625f));
	player.SetCharacter(nullptr);
}

// A save with no location (a character that never logged out of a world) keeps the position the object has
TEST_F(ComponentSaveDataTests, ControllablePhysicsOldSaveKeepsThePosition) {
	tinyxml2::XMLDocument doc;
	Parse(doc, R"(<obj><mf/><inv><items><in t="0"/></items></inv><char cc="5" lwid="1800"/></obj>)");
	Entity player(314, info);
	Character character(314, nullptr);
	player.SetCharacter(&character);
	character.SetEntity(&player);
	character._setXmlData(Print(doc));
	character._doQuickXMLDataParse();
	auto* const physics = player.AddComponent<ControllablePhysicsComponent>(-1);
	physics->SetPosition(NiPoint3(4.0f, 5.0f, 6.0f));
	physics->LoadFromSaveData(character.GetXMLDoc());
	EXPECT_EQ(physics->GetPosition(), NiPoint3(4.0f, 5.0f, 6.0f));
	player.SetCharacter(nullptr);
}

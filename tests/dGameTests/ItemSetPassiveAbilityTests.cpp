#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>

#include <unistd.h>

#include "GameDependencies.h"
#include "ItemSetPassiveAbility.h"
#include "AssetManager.h"
#include "Game.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDScriptComponentTable.h"
#include "CDSkillBehaviorTable.h"
#include "CDBehaviorTemplateTable.h"

// Item set passive abilities come from the CDClient (DarkInspiration set skills) and the item
// scripts linked to the set items (equipmenttriggers). These tests check both against the values
// the server used to hardcode per set ID.

namespace {
	std::array<std::vector<uint32_t>, 5> ReadSkillSets(uint32_t setID) {
		std::array<std::vector<uint32_t>, 5> skillSets;
		auto query = CDClientDatabase::CreatePreppedStmt(
			"SELECT skillSetWith2, skillSetWith3, skillSetWith4, skillSetWith5, skillSetWith6 FROM ItemSets WHERE setID = ?;");
		query.bind(1, static_cast<int>(setID));
		auto result = query.execQuery();
		if (result.eof()) return skillSets;
		for (int i = 0; i < 5; ++i) {
			if (result.fieldIsNull(i)) continue;
			auto skillQuery = CDClientDatabase::CreatePreppedStmt("SELECT SkillID FROM ItemSetSkills WHERE SkillSetID = ?;");
			skillQuery.bind(1, result.getIntField(i));
			auto skills = skillQuery.execQuery();
			while (!skills.eof()) {
				skillSets[i].push_back(skills.getIntField(0));
				skills.nextRow();
			}
		}
		return skillSets;
	}

	std::vector<LOT> ReadItems(uint32_t setID) {
		std::vector<LOT> items;
		auto query = CDClientDatabase::CreatePreppedStmt("SELECT itemIDs FROM ItemSets WHERE setID = ?;");
		query.bind(1, static_cast<int>(setID));
		auto result = query.execQuery();
		if (result.eof()) return items;
		std::string ids = result.getStringField(0);
		std::string token;
		for (const char c : ids + ",") {
			if (c == ',') {
				if (!token.empty()) items.push_back(std::stoi(token));
				token.clear();
			} else if (!std::isspace(static_cast<unsigned char>(c))) {
				token += c;
			}
		}
		return items;
	}

	float Parameter(uint32_t behaviorID, const std::string& name) {
		auto query = CDClientDatabase::CreatePreppedStmt("SELECT value FROM BehaviorParameter WHERE behaviorID = ? AND parameterID = ?;");
		query.bind(1, static_cast<int>(behaviorID));
		query.bind(2, name.c_str());
		auto result = query.execQuery();
		return result.eof() ? -1.0f : static_cast<float>(result.getFloatField(0));
	}

	uint32_t Template(uint32_t behaviorID) {
		auto query = CDClientDatabase::CreatePreppedStmt("SELECT templateID FROM BehaviorTemplate WHERE behaviorID = ?;");
		query.bind(1, static_cast<int>(behaviorID));
		auto result = query.execQuery();
		return result.eof() ? 0 : result.getIntField(0);
	}

	// What a DarkInspiration on-kill behavior ends up doing to the wearer: "<template>=<amount>"
	std::string OnKillEffect(uint32_t behaviorID) {
		constexpr uint32_t TargetCaster = 14;
		constexpr uint32_t Heal = 5;
		constexpr uint32_t Imagination = 13;
		constexpr uint32_t RepairArmor = 22;
		if (Parameter(behaviorID, "faction_list") != 4.0f) return "wrong faction";
		const auto targetCaster = static_cast<uint32_t>(Parameter(behaviorID, "action"));
		if (Template(targetCaster) != TargetCaster) return "not target caster";
		const auto effect = static_cast<uint32_t>(Parameter(targetCaster, "action"));
		switch (Template(effect)) {
		case Heal: return "heal=" + std::to_string(static_cast<int>(Parameter(effect, "health")));
		case Imagination: return "imagination=" + std::to_string(static_cast<int>(Parameter(effect, "imagination")));
		case RepairArmor: return "armor=" + std::to_string(static_cast<int>(Parameter(effect, "armor")));
		default: return "template " + std::to_string(Template(effect));
		}
	}

	// A skillSetTriggerTemplate script in the format the client's equipmenttriggers scripts have
	std::string TriggerScript(const std::string& stat, const std::string& op, const std::string& value, uint32_t skill, uint32_t set, float factionCooldown = 0.0f) {
		std::string script =
			"require('equipmenttriggers/skillSetTriggerTemplate')\n\nfunction onStartup(self)\n"
			"\t--conditions for firing the trigger\n"
			"\tself:SetVar(\"trigger\", {Name=\"Low " + stat + "\", Stat=\"" + stat + "\", Operator=\"" + op + "\", Value=" + value + "} )\n"
			"\t--skill to fire\n\tself:SetVar(\"skillID\", " + std::to_string(skill) + ")\n"
			"\t--how many items from a given set they must have equipped before the skill fires.\n\tself:SetVar(\"itemsRequired\", 4)\n"
			"\t--ID of the skill set they have to have equipped\n\tself:SetVar(\"skillSet\", " + std::to_string(set) + ")\n";
		if (factionCooldown > 0.0f) {
			script += "\t-- Confirms that this is a faction set skill trigger\n\tself:SetVar(\"isFactionSkill\", true)\n"
				"\tself:SetVar(\"factionSkillReady\", true)\n\tself:SetVar(\"factionCooldownTime\", " + std::to_string(static_cast<int>(factionCooldown)) + ")\n";
		}
		return script + "end\n";
	}

	// A client folder with scripts/equipmenttriggers holding the given scripts (name -> text)
	class ClientRes {
	public:
		explicit ClientRes(const std::map<std::string, std::string>& scripts) {
			// ctest runs tests (and other checkouts' ctests) at the same time: the folder is this process's own
			m_Root = std::filesystem::temp_directory_path() / (std::string("dlu_set_trigger_test_") + std::to_string(getpid()) + "_" + ::testing::UnitTest::GetInstance()->current_test_info()->name());
			std::filesystem::remove_all(m_Root);
			std::filesystem::create_directories(m_Root / "res" / "scripts" / "equipmenttriggers");
			std::ofstream(m_Root / "res" / "CDServer.sqlite").close(); // marks an unpacked client
			for (const auto& [name, text] : scripts) {
				std::ofstream(m_Root / "res" / "scripts" / "equipmenttriggers" / name, std::ios::binary) << text;
			}
			Game::assetManager = new AssetManager(m_Root);
			ItemSetPassiveAbility::ClearStatTriggerCache();
		}

		const std::filesystem::path& Root() const { return m_Root; }

		~ClientRes() {
			delete Game::assetManager;
			Game::assetManager = nullptr;
			ItemSetPassiveAbility::ClearStatTriggerCache();
			std::filesystem::remove_all(m_Root);
		}

	private:
		std::filesystem::path m_Root;
	};

	// The scripts the server used to hardcode: name -> stat, skill, set, cooldown
	std::map<std::string, std::string> OldScripts() {
		struct Old { const char* name; const char* stat; uint32_t skill; uint32_t set; float cooldown; };
		constexpr Old old[] = {
			{ "assembly1.lua", "IMAGINATION", 394, 2, 0 }, { "assembly2.lua", "IMAGINATION", 581, 3, 0 }, { "assembly3.lua", "IMAGINATION", 582, 4, 0 },
			{ "assemblyengineer1.lua", "IMAGINATION", 394, 2, 11 }, { "assemblyengineer2.lua", "IMAGINATION", 581, 3, 11 }, { "assemblyengineer3.lua", "IMAGINATION", 582, 4, 11 },
			{ "assemblyinventor1.lua", "IMAGINATION", 394, 25, 11 }, { "assemblyinventor2.lua", "IMAGINATION", 581, 26, 11 }, { "assemblyinventor3.lua", "IMAGINATION", 582, 27, 11 },
			{ "assemblysummoner1.lua", "IMAGINATION", 394, 28, 11 }, { "assemblysummoner2.lua", "IMAGINATION", 581, 29, 11 }, { "assemblysummoner3.lua", "IMAGINATION", 582, 30, 11 },
			{ "sentinelknight1.lua", "ARMOR", 559, 7, 0 }, { "sentinelknight2.lua", "ARMOR", 560, 8, 0 }, { "sentinelknight3.lua", "ARMOR", 561, 9, 0 },
			{ "sentinelspaceranger1.lua", "ARMOR", 1101, 10, 0 }, { "sentinelspaceranger2.lua", "ARMOR", 1102, 11, 0 }, { "sentinelspaceranger3.lua", "ARMOR", 1103, 12, 0 },
			{ "sentinelsamurai1.lua", "ARMOR", 562, 13, 0 }, { "sentinelsamurai2.lua", "ARMOR", 563, 14, 0 }, { "sentinelsamurai3.lua", "ARMOR", 564, 15, 0 },
		};
		std::map<std::string, std::string> scripts;
		for (const auto& o : old) scripts[o.name] = TriggerScript(o.stat, "LESS", "1", o.skill, o.set, o.cooldown);
		return scripts;
	}

	void LoadTables() {
		CDClientManager::GetTable<CDScriptComponentTable>()->LoadValuesFromDatabase();
		CDClientManager::GetTable<CDSkillBehaviorTable>()->LoadValuesFromDatabase();
		CDClientManager::GetTable<CDBehaviorTemplateTable>()->LoadValuesFromDatabase();
	}
}

// Reads trigger scripts from a written client folder (the logger is there for the missing script warning)
class ItemSetPassiveAbilityClientTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST(ItemSetPassiveAbilityTests, ParsesTheClientScriptFormats) {
	// The Assembly (plain and faction) and Sentinel variants as the client has them
	const auto plain = ItemSetPassiveAbility::ParseStatTriggerScript(TriggerScript("IMAGINATION", "LESS", "1", 394, 2));
	ASSERT_TRUE(plain);
	EXPECT_EQ(plain->stat, SetTriggerStat::Imagination);
	EXPECT_EQ(plain->op, SetTriggerOperator::Less);
	EXPECT_FLOAT_EQ(plain->value, 1.0f);
	EXPECT_EQ(plain->skillID, 394);
	EXPECT_EQ(plain->itemsRequired, 4);
	EXPECT_EQ(plain->setID, 2);
	EXPECT_FLOAT_EQ(plain->cooldown, 0.0f);

	const auto faction = ItemSetPassiveAbility::ParseStatTriggerScript(TriggerScript("IMAGINATION", "LESS", "1", 581, 26, 11));
	ASSERT_TRUE(faction);
	EXPECT_EQ(faction->setID, 26);
	EXPECT_FLOAT_EQ(faction->cooldown, 11.0f);

	const auto sentinel = ItemSetPassiveAbility::ParseStatTriggerScript(TriggerScript("ARMOR", "LESS", "1", 559, 7));
	ASSERT_TRUE(sentinel);
	EXPECT_EQ(sentinel->stat, SetTriggerStat::Armor);
	EXPECT_EQ(sentinel->skillID, 559);
}

TEST(ItemSetPassiveAbilityTests, ParsesEveryStatAndOperator) {
	const std::pair<const char*, SetTriggerOperator> operators[] = {
		{ "LESS", SetTriggerOperator::Less }, { "LESS_EQUAL", SetTriggerOperator::LessEqual },
		{ "GREATER", SetTriggerOperator::Greater }, { "GREATER_EQUAL", SetTriggerOperator::GreaterEqual },
		{ "EQUAL", SetTriggerOperator::Equal }, { "NOT_EQUAL", SetTriggerOperator::NotEqual } };
	const std::pair<const char*, SetTriggerStat> stats[] = {
		{ "HEALTH", SetTriggerStat::Health }, { "ARMOR", SetTriggerStat::Armor }, { "IMAGINATION", SetTriggerStat::Imagination } };
	for (const auto& [statName, stat] : stats) {
		for (const auto& [opName, op] : operators) {
			const auto trigger = ItemSetPassiveAbility::ParseStatTriggerScript(TriggerScript(statName, opName, "3", 1, 1));
			ASSERT_TRUE(trigger) << statName << " " << opName;
			EXPECT_EQ(trigger->stat, stat);
			EXPECT_EQ(trigger->op, op);
			EXPECT_FLOAT_EQ(trigger->value, 3.0f);
		}
	}
}

TEST(ItemSetPassiveAbilityTests, RejectsScriptsThatAreNoSetTrigger) {
	// Not running the template, missing vars, unknown stat or operator, commented out vars
	EXPECT_FALSE(ItemSetPassiveAbility::ParseStatTriggerScript("function onFactionTriggerItemEquipped(self)\nself:SetVar(\"skillID\", 1)\nend"));
	EXPECT_FALSE(ItemSetPassiveAbility::ParseStatTriggerScript(""));
	EXPECT_FALSE(ItemSetPassiveAbility::ParseStatTriggerScript("require('equipmenttriggers/skillSetTriggerTemplate')\nfunction onStartup(self)\nself:SetVar(\"skillID\", 1)\nend"));
	EXPECT_FALSE(ItemSetPassiveAbility::ParseStatTriggerScript(TriggerScript("MANA", "LESS", "1", 1, 1)));
	EXPECT_FALSE(ItemSetPassiveAbility::ParseStatTriggerScript(TriggerScript("ARMOR", "NEAR", "1", 1, 1)));
	auto commented = TriggerScript("ARMOR", "LESS", "1", 559, 7);
	commented.replace(commented.find("self:SetVar(\"skillSet\""), 0, "--");
	EXPECT_FALSE(ItemSetPassiveAbility::ParseStatTriggerScript(commented));
}

TEST(ItemSetPassiveAbilityTests, OperatorsCompareTheStatToTheValue) {
	const auto met = [](SetTriggerOperator op, int32_t value, SetTriggerStat stat = SetTriggerStat::Armor) {
		const ItemSetStatTrigger trigger{ SetTriggerStat::Armor, op, 1.0f, 1, 4, 1, 0.0f };
		return trigger.IsMet(stat, value);
	};
	EXPECT_TRUE(met(SetTriggerOperator::Less, 0));
	EXPECT_FALSE(met(SetTriggerOperator::Less, 1));
	EXPECT_TRUE(met(SetTriggerOperator::LessEqual, 1));
	EXPECT_FALSE(met(SetTriggerOperator::LessEqual, 2));
	EXPECT_TRUE(met(SetTriggerOperator::Greater, 2));
	EXPECT_FALSE(met(SetTriggerOperator::Greater, 1));
	EXPECT_TRUE(met(SetTriggerOperator::GreaterEqual, 1));
	EXPECT_FALSE(met(SetTriggerOperator::GreaterEqual, 0));
	EXPECT_TRUE(met(SetTriggerOperator::Equal, 1));
	EXPECT_FALSE(met(SetTriggerOperator::Equal, 0));
	EXPECT_TRUE(met(SetTriggerOperator::NotEqual, 0));
	EXPECT_FALSE(met(SetTriggerOperator::NotEqual, 1));
	// Another stat never meets it
	EXPECT_FALSE(met(SetTriggerOperator::Less, 0, SetTriggerStat::Imagination));
}

TEST_F(ItemSetPassiveAbilityClientTest, StatTriggerScriptLookupIgnoresPathAndCase) {
	ClientRes client(OldScripts());

	const auto* trigger = ItemSetPassiveAbility::GetStatTriggerForScript("scripts\\equipmenttriggers\\assemblyInventor2.lua");
	ASSERT_NE(trigger, nullptr);
	EXPECT_EQ(trigger->stat, SetTriggerStat::Imagination);
	EXPECT_EQ(trigger->skillID, 581);
	EXPECT_EQ(trigger->itemsRequired, 4);
	EXPECT_EQ(trigger->setID, 26);
	EXPECT_FLOAT_EQ(trigger->cooldown, 11.0f);

	trigger = ItemSetPassiveAbility::GetStatTriggerForScript("scripts/equipmenttriggers/sentinelKnight1.lua");
	ASSERT_NE(trigger, nullptr);
	EXPECT_EQ(trigger->stat, SetTriggerStat::Armor);
	EXPECT_EQ(trigger->skillID, 559);
	EXPECT_EQ(trigger->setID, 7);

	// Not in the folder, and not a trigger script
	EXPECT_EQ(ItemSetPassiveAbility::GetStatTriggerForScript("scripts\\equipmenttriggers\\gempack.lua"), nullptr);
	EXPECT_EQ(ItemSetPassiveAbility::GetStatTriggerForScript(""), nullptr);
}

TEST_F(ItemSetPassiveAbilityClientTest, OtherStatsAndOperatorsWorkWithoutCodeChanges) {
	ClientRes client({ { "custom.lua", TriggerScript("HEALTH", "LESS_EQUAL", "2", 393, 99) } });
	const auto* trigger = ItemSetPassiveAbility::GetStatTriggerForScript("scripts\\equipmenttriggers\\custom.lua");
	ASSERT_NE(trigger, nullptr);
	EXPECT_TRUE(trigger->IsMet(SetTriggerStat::Health, 2));
	EXPECT_FALSE(trigger->IsMet(SetTriggerStat::Health, 3));
	EXPECT_FALSE(trigger->IsMet(SetTriggerStat::Armor, 0));
}

TEST_F(ItemSetPassiveAbilityClientTest, MissingClientScriptsGiveNoTriggers) {
	// No client at all
	ItemSetPassiveAbility::ClearStatTriggerCache();
	Game::assetManager = nullptr;
	EXPECT_EQ(ItemSetPassiveAbility::GetStatTriggerForScript("scripts\\equipmenttriggers\\assembly1.lua"), nullptr);

	// A client without the folder
	ClientRes client({});
	std::filesystem::remove_all(client.Root() / "res" / "scripts");
	EXPECT_EQ(ItemSetPassiveAbility::GetStatTriggerForScript("scripts\\equipmenttriggers\\sentinelknight1.lua"), nullptr);
	EXPECT_TRUE(ItemSetPassiveAbility::FindStatTriggers(7, {}).empty());
}

// A small CDClient: items 90001-90002 carry the Summoner rank 1 script, 90003 the Knight rank 1 script and
// 90004 no script; skills 90201 and 90203 are DarkInspiration, 90202 a buff.
class ItemSetPassiveAbilityFixtureTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* sql : {
			"CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);",
			"CREATE TABLE ScriptComponent (id INTEGER, script_name TEXT, client_script_name TEXT);",
			"CREATE TABLE SkillBehavior (skillID INTEGER, locStatus INTEGER, behaviorID INTEGER, imaginationcost INTEGER, cooldowngroup INTEGER, cooldown REAL, inNpcEditor INTEGER, skillIcon INTEGER, oomSkillID TEXT, oomBehaviorEffectID INTEGER, castTypeDesc INTEGER, imBonusUI INTEGER, lifeBonusUI INTEGER, armorBonusUI INTEGER, damageUI INTEGER, hideIcon INTEGER, localize INTEGER, gate_version TEXT, cancelType INTEGER);",
			"CREATE TABLE BehaviorTemplate (behaviorID INTEGER, templateID INTEGER, effectID INTEGER, effectHandle TEXT);",
			// Two items of the set carry the Summoner rank 1 script (set 28), one carries the Knight rank 1 script (set 7)
			"INSERT INTO ComponentsRegistry VALUES (90001, 5, 90101), (90002, 5, 90101), (90003, 5, 90102), (90004, 11, 1);",
			"INSERT INTO ScriptComponent VALUES (90101, 'scripts\\equipmenttriggers\\assemblysummoner1.lua', ''), (90102, 'scripts\\equipmenttriggers\\sentinelKnight1.lua', '');",
			"INSERT INTO SkillBehavior (skillID, behaviorID, imaginationcost, cooldowngroup, cooldown, cancelType) VALUES (90201, 900001, 0, 0, 0, 0), (90202, 900002, 0, 0, 0, 0), (90203, 900003, 0, 0, 0, 0);",
			// 24 = DarkInspiration, 30 = Buff
			"INSERT INTO BehaviorTemplate VALUES (900001, 24, 0, ''), (900002, 30, 0, ''), (900003, 24, 0, '');",
			}) {
			CDClientDatabase::ExecuteDML(sql);
		}
		LoadTables();
		m_Client = std::make_unique<ClientRes>(OldScripts());
	}

	void TearDown() override {
		m_Client.reset();
		TearDownDependencies();
	}

	std::unique_ptr<ClientRes> m_Client;
};

TEST_F(ItemSetPassiveAbilityFixtureTest, StatTriggersComeFromTheItemScriptsOfThatSet) {
	const std::vector<LOT> items = { 90001, 90002, 90003, 90004 };

	const auto summoner = ItemSetPassiveAbility::FindStatTriggers(28, items);
	ASSERT_EQ(summoner.size(), 1); // two items carry the script, the skill is cast once
	EXPECT_EQ(summoner[0].stat, SetTriggerStat::Imagination);
	EXPECT_EQ(summoner[0].skillID, 394);
	EXPECT_EQ(summoner[0].itemsRequired, 4);
	EXPECT_FLOAT_EQ(summoner[0].cooldown, 11.0f);

	const auto knight = ItemSetPassiveAbility::FindStatTriggers(7, items);
	ASSERT_EQ(knight.size(), 1);
	EXPECT_EQ(knight[0].stat, SetTriggerStat::Armor);
	EXPECT_EQ(knight[0].skillID, 559);

	// The scripts only fire for the set they were written for
	EXPECT_TRUE(ItemSetPassiveAbility::FindStatTriggers(9001, items).empty());
}

TEST_F(ItemSetPassiveAbilityFixtureTest, OnKillSkillsAreTheDarkInspirationSetSkills) {
	std::array<std::vector<uint32_t>, 5> skillSets;
	skillSets[2] = { 90202, 90201 }; // with4: a buff and an on-kill skill
	skillSets[3] = { 90201, 90203 }; // with5: the same on-kill skill again and a second one
	skillSets[4] = { 99999 }; // with6: a skill that is not in SkillBehavior

	const auto onKill = ItemSetPassiveAbility::FindOnKillSkills(skillSets);
	ASSERT_EQ(onKill.size(), 2);
	EXPECT_EQ(onKill[0].skillID, 90201);
	EXPECT_EQ(onKill[0].behaviorID, 900001);
	EXPECT_EQ(onKill[0].itemsRequired, 4);
	EXPECT_EQ(onKill[1].skillID, 90203);
	EXPECT_EQ(onKill[1].behaviorID, 900003);
	EXPECT_EQ(onKill[1].itemsRequired, 5);

	EXPECT_TRUE(ItemSetPassiveAbility::FindOnKillSkills({}).empty());
}

// Against the live CDClient, when there is one (DLU_CDSERVER_SQLITE, or build/resServer/CDServer.sqlite).
class ItemSetPassiveAbilityLiveDataTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		std::string path;
		if (const char* env = std::getenv("DLU_CDSERVER_SQLITE")) path = env;
		else path = std::string(PROJECT_SOURCE_DIR) + "/build/resServer/CDServer.sqlite";
		if (!std::filesystem::exists(path)) GTEST_SKIP() << "No CDServer.sqlite at " << path;

		SetUpDependencies();
		CDClientDatabase::Connect(path);
		CDClientDatabase::ExecuteDML("PRAGMA query_only = ON;"); // never write to the live CDClient
		LoadTables();
		m_Client = std::make_unique<ClientRes>(OldScripts());
	}

	void TearDown() override {
		m_Client.reset();
		if (!IsSkipped()) TearDownDependencies();
	}

	std::unique_ptr<ClientRes> m_Client;
};

TEST_F(ItemSetPassiveAbilityLiveDataTest, StatTriggersMatchTheOldHardcodedSets) {
	// set ID -> (trigger, skill) the server used to hardcode, all at 4 items
	const std::map<uint32_t, std::pair<SetTriggerStat, uint32_t>> expected = {
		{ 2, { SetTriggerStat::Imagination, 394 } }, { 25, { SetTriggerStat::Imagination, 394 } }, { 28, { SetTriggerStat::Imagination, 394 } },
		{ 3, { SetTriggerStat::Imagination, 581 } }, { 26, { SetTriggerStat::Imagination, 581 } }, { 29, { SetTriggerStat::Imagination, 581 } },
		{ 4, { SetTriggerStat::Imagination, 582 } }, { 27, { SetTriggerStat::Imagination, 582 } }, { 30, { SetTriggerStat::Imagination, 582 } },
		{ 7, { SetTriggerStat::Armor, 559 } }, { 8, { SetTriggerStat::Armor, 560 } }, { 9, { SetTriggerStat::Armor, 561 } },
		{ 10, { SetTriggerStat::Armor, 1101 } }, { 11, { SetTriggerStat::Armor, 1102 } }, { 12, { SetTriggerStat::Armor, 1103 } },
		{ 13, { SetTriggerStat::Armor, 562 } }, { 14, { SetTriggerStat::Armor, 563 } }, { 15, { SetTriggerStat::Armor, 564 } },
	};

	for (uint32_t setID = 1; setID <= 60; ++setID) {
		const auto triggers = ItemSetPassiveAbility::FindStatTriggers(setID, ReadItems(setID));
		const auto it = expected.find(setID);
		if (it == expected.end()) {
			EXPECT_TRUE(triggers.empty()) << "set " << setID;
			continue;
		}
		ASSERT_EQ(triggers.size(), 1) << "set " << setID;
		EXPECT_EQ(triggers[0].stat, it->second.first) << "set " << setID;
		EXPECT_EQ(triggers[0].skillID, it->second.second) << "set " << setID;
		EXPECT_EQ(triggers[0].itemsRequired, 4) << "set " << setID;
		// The faction (Assembly) scripts have an 11 second cooldown, the Sentinel scripts none
		EXPECT_FLOAT_EQ(triggers[0].cooldown, it->second.first == SetTriggerStat::Imagination ? 11.0f : 0.0f) << "set " << setID;
	}
}

// The client's own scripts, when DLU_CLIENT_RES names its res folder, give the sets the server used to hardcode
TEST(ItemSetPassiveAbilityTests, TheClientScriptsMatchTheOldHardcodedValues) {
	const char* res = std::getenv("DLU_CLIENT_RES");
	if (!res) GTEST_SKIP() << "DLU_CLIENT_RES is not set";

	for (const auto& [name, text] : OldScripts()) {
		const auto expected = ItemSetPassiveAbility::ParseStatTriggerScript(text);
		std::ifstream file(std::filesystem::path(res) / "scripts" / "equipmenttriggers" / name, std::ios::binary);
		ASSERT_TRUE(file) << name;
		const std::string real((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		const auto parsed = ItemSetPassiveAbility::ParseStatTriggerScript(real);
		ASSERT_TRUE(parsed) << name;
		ASSERT_TRUE(expected) << name;
		EXPECT_EQ(parsed->stat, expected->stat) << name;
		EXPECT_EQ(parsed->op, expected->op) << name;
		EXPECT_FLOAT_EQ(parsed->value, expected->value) << name;
		EXPECT_EQ(parsed->skillID, expected->skillID) << name;
		EXPECT_EQ(parsed->itemsRequired, expected->itemsRequired) << name;
		EXPECT_EQ(parsed->setID, expected->setID) << name;
		EXPECT_FLOAT_EQ(parsed->cooldown, expected->cooldown) << name;
	}
}

TEST_F(ItemSetPassiveAbilityLiveDataTest, OnKillSkillsMatchTheOldHardcodedSets) {
	// set ID -> (items, effect) the server used to hardcode on enemy smash
	const std::map<uint32_t, std::pair<uint32_t, std::string>> expected = {
		{ 42, { 5, "heal=3" } }, // Bat Lord
		{ 8, { 5, "armor=1" } }, { 9, { 5, "armor=1" } }, // Knight
		{ 11, { 5, "armor=1" } }, { 12, { 5, "armor=1" } }, // Space Ranger
		{ 14, { 5, "armor=1" } }, { 15, { 5, "armor=1" } }, // Samurai
		{ 16, { 4, "imagination=1" } }, { 17, { 4, "imagination=2" } }, { 18, { 4, "imagination=3" } }, // Sorcerer
		{ 19, { 4, "imagination=1" } }, { 20, { 4, "imagination=2" } }, { 21, { 4, "imagination=3" } }, // Space Marauder
		{ 22, { 4, "imagination=1" } }, { 23, { 4, "imagination=2" } }, { 24, { 4, "imagination=3" } }, // Shinobi
	};

	for (const auto& [setID, expectation] : expected) {
		const auto onKill = ItemSetPassiveAbility::FindOnKillSkills(ReadSkillSets(setID));
		ASSERT_FALSE(onKill.empty()) << "set " << setID;
		// The first on-kill skill is the one the server hardcoded; the data can add more
		// (e.g. the rank 2 and 3 Paradox team imagination at 4 and 5 items)
		EXPECT_EQ(onKill[0].itemsRequired, expectation.first) << "set " << setID;
		EXPECT_EQ(OnKillEffect(onKill[0].behaviorID), expectation.second) << "set " << setID;
	}

	// The rank 1 Sentinel sets were hardcoded to repair armor at 5 items, but only have 4 items
	for (const uint32_t setID : { 7, 10, 13 }) {
		EXPECT_LT(ReadItems(setID).size(), 5) << "set " << setID;
		EXPECT_TRUE(ItemSetPassiveAbility::FindOnKillSkills(ReadSkillSets(setID)).empty()) << "set " << setID;
	}
}

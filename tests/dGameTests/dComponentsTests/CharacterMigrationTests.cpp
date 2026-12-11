// The one-time fixes a character xml from an older version gets when its player loads: each version step run from the
// version before it, the version written, and a second run changing nothing. The whole character xml is compared.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "CDMissionTasksTable.h"
#include "CDMissionsTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ControllablePhysicsComponent.h"
#include "Database.h"
#include "Entity.h"
#include "FlagComponent.h"
#include "InventoryComponent.h"
#include "LevelProgressionComponent.h"
#include "MissionComponent.h"
#include "PetControlComponent.h"
#include "User.h"
#include "dServer.h"
#include "dZoneManager.h"
#include "eMissionTaskType.h"
#include "eReplicaComponentType.h"
#include "eCharacterVersion.h"
#include "tinyxml2.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <regex>
#include <set>
#include <string>
#include <vector>

namespace {
	// Persistent ids come from a range the whole test process shares
	class MigrationDatabase : public TestSQLDatabase {
	public:
		IObjectIdTracker::Range GetPersistentIdRange() override { return { 0x10000, 0x7FFFFFFF }; }
	};

	constexpr LOT JAY_ITEM_ONE = 14474;
	constexpr LOT JAY_ITEM_TWO = 14493;
	constexpr LOT OTHER_ITEM = 7771;
	constexpr LOT PET_EGG = 7772;
	constexpr uint32_t RACE_ONE = 5001;
	constexpr uint32_t RACE_TWO = 5002;
	constexpr uint32_t RACE_META = 5000;
	constexpr uint32_t EXPLORER = 937;

	// The completed missions are kept in a hash table: their order in <done> is not the save's
	std::string SortDone(const std::string& xml) {
		const auto begin = xml.find("<done>");
		const auto end = xml.find("</done>");
		if (begin == std::string::npos || end == std::string::npos) return xml;
		std::vector<std::string> entries;
		const std::string inner = xml.substr(begin + 6, end - begin - 6);
		for (size_t at = 0; at < inner.size();) {
			const auto close = inner.find("/>", at);
			entries.push_back(inner.substr(at, close + 2 - at));
			at = close + 2;
		}
		std::sort(entries.begin(), entries.end());
		std::string sorted;
		for (const auto& entry : entries) sorted += entry;
		return xml.substr(0, begin + 6) + sorted + xml.substr(end);
	}

	// The clock values of a save
	std::string Normalize(const std::string& xml) {
		static const std::regex clock(R"#( (time|stime|vd|cts)="[0-9]+")#");
		// A save written after a load has <vl> and <ue> in the other order
		return std::regex_replace(std::regex_replace(SortDone(xml), clock, " $1=\"*\""), std::regex("<vl/><ue/>"), "<ue/><vl/>");
	}
}

class CharacterMigrationTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;

	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	LevelProgressionComponent* level{};
	PetControlComponent* pets{};

	void SetUp() override {
		SetUpDependencies();
		Database::_setDatabase(new MigrationDatabase());
		Game::zoneManager->LoadZone(LWOZONEID(1800, 2, 0));
		static_cast<dServerMock*>(Game::server)->SetZoneId(1800);
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		for (const LOT lot : { JAY_ITEM_ONE, JAY_ITEM_TWO, OTHER_ITEM, PET_EGG }) RegisterLot(lot);
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);

		auto& rows = CDClientManager::GetEntriesMutable<CDMissionsTable>();
		for (const uint32_t id : { 1789u, 1927u, 502u, 593u, 938u, 284u, 754u, EXPLORER, RACE_ONE, RACE_TWO, RACE_META }) rows.push_back(Row(id));
		CDMissionTasks task{};
		task.id = RACE_META;
		task.taskType = static_cast<uint32_t>(eMissionTaskType::RACING);
		task.target = RACE_ONE;
		task.targetGroup = std::to_string(RACE_TWO);
		task.targetValue = 3;
		task.taskParam1 = "4";
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().push_back(task);
	}

	void TearDown() override {
		Unload();
		CDClientManager::GetEntriesMutable<CDMissionsTable>().clear();
		CDClientManager::GetEntriesMutable<CDMissionTasksTable>().clear();
		TearDownDependencies();
	}

	void Unload() {
		if (player) {
			Game::entityManager->_removeEntity(PLAYER);
			player->SetCharacter(nullptr);
		}
		player.reset();
		character.reset();
		user.reset();
	}

	static void RegisterLot(const LOT lot) {
		const auto componentID = static_cast<uint32_t>(97000 + lot);
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(lot), componentID);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(lot), componentID);
		CDItemComponent component{};
		component.id = componentID;
		component.stackSize = 1;
		CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, component);
	}

	// A mission with nothing to reward
	static CDMissions Row(const uint32_t id) {
		CDMissions row{};
		row.id = id;
		row.isMission = true;
		row.repeatable = false;
		row.cooldownTime = -1;
		row.offer_objectID = -1;
		row.target_objectID = -1;
		for (auto* const item : { &row.reward_item1, &row.reward_item2, &row.reward_item3, &row.reward_item4,
			&row.reward_item1_repeatable, &row.reward_item2_repeatable, &row.reward_item3_repeatable, &row.reward_item4_repeatable }) *item = LOT_NULL;
		row.reward_item1_count = row.reward_item2_count = row.reward_item3_count = row.reward_item4_count = -1;
		row.reward_item1_repeat_count = row.reward_item2_repeat_count = row.reward_item3_repeat_count = row.reward_item4_repeat_count = -1;
		return row;
	}

	// A player loaded from this save as a world loads one
	void Load(const std::string& xml) {
		Unload();
		user = std::make_unique<User>(UNASSIGNED_SYSTEM_ADDRESS, "tester", "key");
		character = std::make_unique<Character>(1, user.get());
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		character->_setXmlData(xml);
		character->_doQuickXMLDataParse();
		const auto& doc = character->GetXMLDoc();

		// The inventory reads its save when it is made
		player->AddComponent<InventoryComponent>(-1);
		auto* const missions = player->AddComponent<MissionComponent>(-1);
		auto* const flags = player->AddComponent<FlagComponent>(-1);
		auto* const characterComponent = player->AddComponent<CharacterComponent>(-1, character.get(), UNASSIGNED_SYSTEM_ADDRESS);
		auto* const physics = player->AddComponent<ControllablePhysicsComponent>(-1);
		level = player->AddComponent<LevelProgressionComponent>(-1);
		pets = player->AddComponent<PetControlComponent>(-1);
		Game::entityManager->_addEntity(player.get());
		missions->LoadFromSaveData(doc);
		flags->LoadFromSaveData(doc);
		characterComponent->LoadFromSaveData(doc);
		physics->LoadFromSaveData(doc);
		level->LoadFromSaveData(doc);
		pets->LoadFromSaveData(doc);
	}

	// The ids new items get come from a range the whole process shares: left out unless a test compares them
	bool hideNewIds = true;

	// The last save as written, for loading again
	std::string lastRaw;

	std::string Save() {
		character->SaveXMLToDatabase();
		lastRaw = character->GetXMLData();
		auto xml = Normalize(lastRaw);
		if (hideNewIds) xml = std::regex_replace(xml, std::regex(R"X((<i l="[0-9]+" id=")[0-9]{15,}(["]))X"), "$1*$2");
		return xml;
	}

	// The save of a character at this version, with these sections
	static std::string BuildXml(const eCharacterVersion version, const std::string& sections, const uint32_t levelNumber = 20) {
		return R"(<obj v="1"><mf/><char cc="1" gm="0"/>)" + sections + "<lvl l=\"" + std::to_string(levelNumber) + "\" cv=\"" + std::to_string(static_cast<uint32_t>(version)) + "\" sb=\"500\"/></obj>";
	}

	// That save loaded and brought up to date, as it is saved
	std::string Migrate(const eCharacterVersion version, const std::string& sections, const uint32_t levelNumber = 20) {
		Load(BuildXml(version, sections, levelNumber));
		level->MigrateCharacter();
		return Save();
	}

	// What loading the migrated save and migrating again saves
	std::string MigrateAgain(const std::string&) {
		Load(lastRaw);
		level->MigrateCharacter();
		return Save();
	}
};

namespace {
	const std::string Done(const uint32_t id) { return "<m id=\"" + std::to_string(id) + "\" cct=\"1\" cts=\"5\" state=\"8\"/>"; }
	const std::string Missions(const std::string& done) { return "<mis><done>" + done + "</done><cur/></mis>"; }
	constexpr const char* EmptyInventory = "<inv><bag/><items><in t=\"0\"/></items></inv>";
}

// Every step, from the first one: nothing in the save needs fixing, so only the version moves
TEST_F(CharacterMigrationTests, CleanSaveFromLiveOnlyGainsTheVersion) {
	const auto saved = Migrate(eCharacterVersion::LIVE, "<flag/>" + std::string(EmptyInventory) + Missions(""));
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><inv csl="-1"><bag><b t="0" m="20"/><b t="1" m="40"/><b t="14" m="40"/></bag><items nn="1"><in t="0"/><in t="1"/><in t="14"/></items><grps/></inv><mis><done/><cur/><ts/></mis><lvl l="20" cv="9" sb="525"/><res/><pet a="0"/></obj>)X") << saved;
	EXPECT_EQ(level->GetCharacterVersion(), eCharacterVersion::UP_TO_DATE);
	EXPECT_EQ(MigrateAgain(saved), saved);
}

// LIVE: a player who joined a faction gets the joined-a-faction flag
TEST_F(CharacterMigrationTests, FactionFlags) {
	const auto saved = Migrate(eCharacterVersion::LIVE, "<flag><f id=\"0\" v=\"" + std::to_string(1ULL << 46) + "\"/></flag>" + EmptyInventory + Missions(""));
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag><f id="0" v="105553116266496"/></flag><inv csl="-1"><bag><b t="0" m="20"/><b t="1" m="40"/><b t="14" m="40"/></bag><items nn="1"><in t="0"/><in t="1"/><in t="14"/></items><grps/></inv><mis><done/><cur/><ts/></mis><lvl l="20" cv="9" sb="525"/><res/><pet a="0"/></obj>)X") << saved;
	EXPECT_EQ(MigrateAgain(saved), saved);
}

// The same save already at PLAYER_FACTION_FLAGS is left alone
TEST_F(CharacterMigrationTests, FactionFlagsNotRepeatedFromALaterVersion) {
	const auto saved = Migrate(eCharacterVersion::PLAYER_FACTION_FLAGS, "<flag><f id=\"0\" v=\"" + std::to_string(1ULL << 46) + "\"/></flag>" + EmptyInventory + Missions(""));
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag><f id="0" v="70368744177664"/></flag><inv csl="-1"><bag><b t="0" m="20"/><b t="1" m="40"/><b t="14" m="40"/></bag><items nn="1"><in t="0"/><in t="1"/><in t="14"/></items><grps/></inv><mis><done/><cur/><ts/></mis><lvl l="20" cv="9" sb="525"/><res/><pet a="0"/></obj>)X") << saved;
}

// PLAYER_FACTION_FLAGS: the model vault is as big as the item vault
TEST_F(CharacterMigrationTests, VaultSize) {
	const auto saved = Migrate(eCharacterVersion::PLAYER_FACTION_FLAGS, "<flag/><inv><bag><b t=\"1\" m=\"80\"/><b t=\"14\" m=\"40\"/></bag><items><in t=\"0\"/></items></inv>" + Missions(""));
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><inv csl="-1"><bag><b t="0" m="20"/><b t="1" m="80"/><b t="14" m="80"/></bag><items nn="1"><in t="0"/><in t="1"/><in t="14"/></items><grps/></inv><mis><done/><cur/><ts/></mis><lvl l="20" cv="9" sb="525"/><res/><pet a="0"/></obj>)X") << saved;
	EXPECT_EQ(MigrateAgain(saved), saved);
}

// VAULT_SIZE: a level 20 player has the higher speed base
TEST_F(CharacterMigrationTests, SpeedBase) {
	const auto saved = Migrate(eCharacterVersion::VAULT_SIZE, "<flag/>" + std::string(EmptyInventory) + Missions(""), 25);
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><inv csl="-1"><bag><b t="0" m="20"/></bag><items nn="1"><in t="0"/></items><grps/></inv><mis><done/><cur/><ts/></mis><lvl l="25" cv="9" sb="525"/><res/><pet a="0"/></obj>)X") << saved;
	EXPECT_EQ(MigrateAgain(saved), saved);
}

// SPEED_BASE: the items of the two Jay missions are taken away from a player who completed them (bag and vault), the
// other items and the item of a mission not completed stay
TEST_F(CharacterMigrationTests, NinjagoJayItems) {
	const std::string items = "<inv><bag/><items><in t=\"0\"><i l=\"14474\" id=\"101\" s=\"0\" c=\"1\"/><i l=\"14493\" id=\"102\" s=\"1\" c=\"1\"/><i l=\"7771\" id=\"103\" s=\"2\" c=\"1\"/></in>"
		"<in t=\"1\"><i l=\"14474\" id=\"104\" s=\"0\" c=\"1\"/><i l=\"14493\" id=\"105\" s=\"1\" c=\"1\"/></in></items></inv>";
	const auto saved = Migrate(eCharacterVersion::SPEED_BASE, "<flag/>" + items + Missions(Done(1789)));
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><inv csl="-1"><bag><b t="0" m="20"/><b t="1" m="40"/></bag><items nn="1"><in t="0"><i l="14493" id="*" s="1" c="1" b="false" eq="false" sk="0" parent="0"/><i l="7771" id="*" s="2" c="1" b="false" eq="false" sk="0" parent="0"/></in><in t="1"><i l="14493" id="*" s="1" c="1" b="false" eq="false" sk="0" parent="0"/></in></items><grps/></inv><mis><done><m state="8" id="1789" cct="1" cts="*"/></done><cur/><ts/></mis><lvl l="20" cv="9" sb="500"/><res/><pet a="0"/></obj>)X") << saved;
	EXPECT_EQ(MigrateAgain(saved), saved);
	const auto both = Migrate(eCharacterVersion::SPEED_BASE, "<flag/>" + items + Missions(Done(1789) + Done(1927)));
	EXPECT_EQ(both, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><inv csl="-1"><bag><b t="0" m="20"/><b t="1" m="40"/></bag><items nn="1"><in t="0"><i l="7771" id="*" s="2" c="1" b="false" eq="false" sk="0" parent="0"/></in><in t="1"/></items><grps/></inv><mis><done><m state="8" id="1789" cct="1" cts="*"/><m state="8" id="1927" cct="1" cts="*"/></done><cur/><ts/></mis><lvl l="20" cv="9" sb="500"/><res/><pet a="0"/></obj>)X") << both;
}

// NJ_JAYMISSIONS: the explorer mission completes when the five zone missions are complete
TEST_F(CharacterMigrationTests, NexusForceExplorer) {
	const auto saved = Migrate(eCharacterVersion::NJ_JAYMISSIONS, "<flag/>" + std::string(EmptyInventory) + Missions(Done(502) + Done(593) + Done(938) + Done(284) + Done(754)));
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;1;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><inv csl="-1"><bag><b t="0" m="20"/></bag><items nn="1"><in t="0"/></items><grps/></inv><mis><done><m state="8" id="284" cct="1" cts="*"/><m state="8" id="502" cct="1" cts="*"/><m state="8" id="593" cct="1" cts="*"/><m state="8" id="754" cct="1" cts="*"/><m state="8" id="937" cct="1" cts="*"/><m state="8" id="938" cct="1" cts="*"/></done><cur/><ts><type v=""><st sub="" val="1"/></type></ts></mis><lvl l="20" cv="9" sb="500"/><res/><pet a="0"/></obj>)X") << saved;
	EXPECT_EQ(MigrateAgain(saved), saved);
	const auto missing = Migrate(eCharacterVersion::NJ_JAYMISSIONS, "<flag/>" + std::string(EmptyInventory) + Missions(Done(502) + Done(593) + Done(938) + Done(284)));
	EXPECT_EQ(missing, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><inv csl="-1"><bag><b t="0" m="20"/></bag><items nn="1"><in t="0"/></items><grps/></inv><mis><done><m state="8" id="284" cct="1" cts="*"/><m state="8" id="502" cct="1" cts="*"/><m state="8" id="593" cct="1" cts="*"/><m state="8" id="938" cct="1" cts="*"/></done><cur/><ts/></mis><lvl l="20" cv="9" sb="500"/><res/><pet a="0"/></obj>)X") << missing;
}

// NEXUS_FORCE_EXPLORER: a pet's id loses the persistent bit, in the pet list and in the sub key of its item; a pet
// whose item is not found is not kept
TEST_F(CharacterMigrationTests, PetIds) {
	const std::string items = "<inv><bag/><items><in t=\"0\"><i l=\"7772\" id=\"101\" s=\"0\" c=\"1\" sk=\"4294967301\"/></in></items></inv>";
	const std::string pet = "<pet a=\"0\"><p id=\"4294967301\" l=\"7772\" m=\"1\" n=\"Rex\" t=\"0\"/><p id=\"4294967302\" l=\"7772\" m=\"1\" n=\"Lost\" t=\"0\"/></pet>";
	const auto saved = Migrate(eCharacterVersion::NEXUS_FORCE_EXPLORER, "<flag/>" + items + pet + Missions(""));
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><inv csl="-1"><bag><b t="0" m="20"/></bag><items nn="1"><in t="0"><i l="7772" id="*" s="0" c="1" b="false" eq="false" sk="5" parent="0"/></in></items><grps/></inv><pet a="0"><p id="5" l="7772" m="1" n="Rex" t="0"/></pet><mis><done/><cur/><ts/></mis><lvl l="20" cv="9" sb="500"/><res/></obj>)X") << saved;
	EXPECT_EQ(MigrateAgain(saved), saved);
}

// PET_IDS: every item gets a new persistent id (the ids come from a range of the process, so they are compared apart)
TEST_F(CharacterMigrationTests, ItemIds) {
	hideNewIds = false;
	const std::string items = "<inv><bag/><items><in t=\"0\"><i l=\"7771\" id=\"101\" s=\"0\" c=\"1\"/><i l=\"7771\" id=\"102\" s=\"1\" c=\"3\"/></in><in t=\"1\"><i l=\"7771\" id=\"103\" s=\"0\" c=\"1\"/></in></items></inv>";
	const auto saved = Migrate(eCharacterVersion::PET_IDS, "<flag/>" + items + Missions(""));
	static const std::regex ids(R"#( id="([0-9]+)" s=")#");
	std::set<std::string> seen;
	for (std::sregex_iterator it(saved.begin(), saved.end(), ids), end; it != end; ++it) seen.insert((*it)[1]);
	EXPECT_EQ(seen.size(), 3u) << saved;
	for (const auto* old : { "101", "102", "103" }) EXPECT_FALSE(seen.contains(old)) << saved;
	EXPECT_EQ(std::regex_replace(saved, ids, " id=\"*\" s=\""), R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><inv csl="-1"><bag><b t="0" m="20"/><b t="1" m="40"/></bag><items nn="1"><in t="0"><i l="7771" id="*" s="0" c="1" b="false" eq="false" sk="0" parent="0"/><i l="7771" id="*" s="1" c="3" b="false" eq="false" sk="0" parent="0"/></in><in t="1"><i l="7771" id="*" s="0" c="1" b="false" eq="false" sk="0" parent="0"/></in></items><grps/></inv><mis><done/><cur/><ts/></mis><lvl l="20" cv="9" sb="500"/><res/><pet a="0"/></obj>)X") << saved;
	EXPECT_EQ(MigrateAgain(saved), saved);
}

// INVENTORY_PERSISTENT_IDS: a racing meta mission counts the race missions the player completed
TEST_F(CharacterMigrationTests, RacingMetaMissions) {
	const std::string cur = "<mis><done>" + Done(RACE_ONE) + Done(RACE_TWO) + "</done><cur><m id=\"5000\" o=\"1\"><sv v=\"0\"/></m></cur></mis>";
	const auto saved = Migrate(eCharacterVersion::INVENTORY_PERSISTENT_IDS, "<flag/>" + std::string(EmptyInventory) + cur);
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><inv csl="-1"><bag><b t="0" m="20"/></bag><items nn="1"><in t="0"/></items><grps/></inv><mis><done><m state="8" id="5001" cct="1" cts="*"/><m state="8" id="5002" cct="1" cts="*"/></done><cur><m o="1" state="4294967295" id="5000"><sv v="2"/></m></cur><ts/></mis><lvl l="20" cv="9" sb="500"/><res/><pet a="0"/></obj>)X") << saved;
	EXPECT_EQ(MigrateAgain(saved), saved);
}

// A save that is up to date is not touched
TEST_F(CharacterMigrationTests, UpToDateSaveIsNotMigrated) {
	const std::string items = "<inv><bag/><items><in t=\"0\"><i l=\"14474\" id=\"101\" s=\"0\" c=\"1\"/></in></items></inv>";
	const auto saved = Migrate(eCharacterVersion::UP_TO_DATE, "<flag><f id=\"0\" v=\"" + std::to_string(1ULL << 46) + "\"/></flag>" + items + Missions(Done(1789)), 25);
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag><f id="0" v="70368744177664"/></flag><inv csl="-1"><bag><b t="0" m="20"/></bag><items nn="1"><in t="0"><i l="14474" id="101" s="0" c="1" b="false" eq="false" sk="0" parent="0"/></in></items><grps/></inv><mis><done><m state="8" id="1789" cct="1" cts="*"/></done><cur/><ts/></mis><lvl l="25" cv="9" sb="500"/><res/><pet a="0"/></obj>)X") << saved;
}

// A save from before the first live version fix goes through every step
TEST_F(CharacterMigrationTests, ReleaseSaveGoesThroughEveryStep) {
	const auto saved = Migrate(eCharacterVersion::RELEASE, "<flag><f id=\"0\" v=\"" + std::to_string(1ULL << 46) + "\"/></flag>" + EmptyInventory + Missions(""), 25);
	EXPECT_EQ(saved, R"X(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag><f id="0" v="105553116266496"/></flag><inv csl="-1"><bag><b t="0" m="20"/><b t="1" m="40"/><b t="14" m="40"/></bag><items nn="1"><in t="0"/><in t="1"/><in t="14"/></items><grps/></inv><mis><done/><cur/><ts/></mis><lvl l="25" cv="9" sb="525"/><res/><pet a="0"/></obj>)X") << saved;
	EXPECT_EQ(level->GetCharacterVersion(), eCharacterVersion::UP_TO_DATE);
	EXPECT_EQ(MigrateAgain(saved), saved);
}

// The player's flags (<flag>), unlocked emotes (<char><ue>) and world respawn checkpoints (<res>): the whole character
// xml a save writes, pinned byte for byte, for saves in the usual layout, odd ones and ones missing these sections.
// Only the load (each component's LoadFromSaveData), the save and the flag messages are used, so the pins hold
// whichever object keeps the state.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ControllablePhysicsComponent.h"
#include "Entity.h"
#include "GameMessages.h"
#include "FlagComponent.h"
#include "MissionComponent.h"
#include "MissionMessages.h"
#include "User.h"
#include "dServer.h"
#include "tinyxml2.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <regex>
#include <string>
#include <vector>

namespace {
	// The play time and the vote day change with the clock: their values are left out of the pins
	std::string Normalize(const std::string& xml) {
		static const std::regex clock(R"#( (time|stime|vd)="[0-9]+")#");
		return std::regex_replace(xml, clock, " $1=\"*\"");
	}

	// The <flag> section with its entries sorted
	std::string WithSortedFlags(const std::string& xml) {
		const auto begin = xml.find("<flag>");
		const auto end = xml.find("</flag>");
		if (begin == std::string::npos || end == std::string::npos) return xml;
		std::vector<std::string> entries;
		std::string inner = xml.substr(begin + 6, end - begin - 6);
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

	std::string Print(const tinyxml2::XMLDocument& doc) {
		tinyxml2::XMLPrinter printer(nullptr, true);
		doc.Print(&printer);
		return printer.CStr();
	}
}

class PlayerStateSaveTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	// PlayerFlags rows of the test: two session-only flags (bucket 140 and 141)
	static constexpr int32_t SESSION_FLAG = 9001;
	static constexpr int32_t OTHER_SESSION_FLAG = 9050;

	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;

	void SetUp() override {
		SetUpDependencies();
		Game::zoneManager->LoadZone(LWOZONEID(1800, 2, 0));
		static_cast<dServerMock*>(Game::server)->SetZoneId(1800);
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
		CDClientDatabase::ExecuteDML("INSERT INTO PlayerFlags VALUES (9001, 1, 0, 0), (9050, 1, 0, 0);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
	}

	void TearDown() override {
		Unload();
		TearDownDependencies();
	}

	void Unload() {
		if (player) player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		user.reset();
	}

	// A player loaded from this save as a world loads one: the character record, then each component's save data
	void Load(const std::string& xml) {
		Unload();
		user = std::make_unique<User>(UNASSIGNED_SYSTEM_ADDRESS, "tester", "key");
		character = std::make_unique<Character>(1, user.get());
		player = std::make_unique<Entity>(PLAYER, info);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());

		auto* const missions = player->AddComponent<MissionComponent>(-1);
		auto* const flags = player->AddComponent<FlagComponent>(-1);
		auto* const characterComponent = player->AddComponent<CharacterComponent>(-1, character.get(), UNASSIGNED_SYSTEM_ADDRESS);
		auto* const physics = player->AddComponent<ControllablePhysicsComponent>(-1);

		character->_setXmlData(xml);
		character->_doQuickXMLDataParse();
		const auto& doc = character->GetXMLDoc();
		missions->LoadFromSaveData(doc);
		flags->LoadFromSaveData(doc);
		characterComponent->LoadFromSaveData(doc);
		physics->LoadFromSaveData(doc);
	}

	std::string Save() {
		character->SaveXMLToDatabase();
		return Normalize(character->GetXMLData());
	}

	// The server setting or clearing a flag (no client sent it)
	void SetFlag(const int32_t flag, const bool value) {
		GameMessages::SetFlag msg;
		msg.target = PLAYER;
		msg.iFlagID = flag;
		msg.bFlag = value;
		GameMessages::SetFlagEvent event(msg);
		ASSERT_TRUE(player->HandleMsg(event));
	}

	bool GetFlag(const int32_t flag) {
		GameMessages::GetFlag msg;
		msg.target = PLAYER;
		msg.flagID = flag;
		EXPECT_TRUE(player->HandleMsg(msg));
		return msg.flag;
	}
};

namespace {
	constexpr const char* Stats = "0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;";

	// A save in the usual layout, with an odd flag section: buckets out of order, a session flag, entries that are
	// not numbers and an emote unlocked twice
	const std::string Usual = std::string(R"(<obj v="1"><mf hc="1" hs="2" t="3" l="4" lh="5" rh="6" es="7" ess="8" ms="9"/>)") +
		R"(<char acct="1" cc="10" gm="0" ls="0" lzx="1" lzy="2" lzz="3" lzrx="0" lzry="0" lzrz="0" lzrw="1" stt=")" + Stats + R"(">)" +
		R"(<vl><l id="1000" cid="0"/></vl><ue><e id="115"/><e id="383"/><e id="115"/></ue><zs/></char>)" +
		R"(<flag><f id="3" v="9"/><f id="0" v="5"/><f id="1" v="abc"/><f id="140" v="1099511627776"/><s si="9050"/><f id="x" v="3"/></flag>)" +
		R"(<res><r w="1200" x="4" y="5" z="6"/><r w="1100" x="1.5" y="2.5" z="-3.5"/></res><mis><done/><cur/></mis></obj>)";

	// What character creation writes (UserManager), cut down to what these components read
	const std::string NewCharacter = std::string(R"(<obj v="1"><mf hc="1" hs="2" hd="0" t="3" l="4" hdc="0" cd="5" lh="6" rh="7" es="8" ess="9" ms="10"/>)") +
		R"(<char acct="1" cc="0" gm="0" ft="0" ls="0" lzx="-626.5847" lzy="613.3515" lzz="-28.6374" lzrx="0.0" lzry="0.7015" lzrz="0.0" lzrw="0.7126" stt=")" + Stats + R"(">)" +
		R"(<vl><l id="1000" cid="0"/></vl></char><dest hm="4" hc="4" im="0" ic="0" am="0" ac="0" d="0"/><inv><bag/><items><in t="0"/></items></inv>)" +
		R"(<lvl l="1" cv="7" sb="500"/><flag></flag></obj>)";
}

// Loading reads every flag bucket and session flag; entries that are not numbers do not count as flags
TEST_F(PlayerStateSaveTests, FlagsAreRead) {
	Load(Usual);
	EXPECT_TRUE(GetFlag(0));
	EXPECT_FALSE(GetFlag(1));
	EXPECT_TRUE(GetFlag(2));
	EXPECT_TRUE(GetFlag(192));
	EXPECT_FALSE(GetFlag(193));
	EXPECT_TRUE(GetFlag(195));
	EXPECT_FALSE(GetFlag(64));
	EXPECT_TRUE(GetFlag(140 * 64 + 40));
	EXPECT_TRUE(GetFlag(OTHER_SESSION_FLAG));
	EXPECT_FALSE(GetFlag(SESSION_FLAG));
}

TEST_F(PlayerStateSaveTests, UsualSaveIsWrittenBackAsBefore) {
	Load(Usual);
	SetFlag(650, true);
	SetFlag(0, false);
	SetFlag(SESSION_FLAG, true);
	SetFlag(193, true);
	player->GetComponent<CharacterComponent>()->SetRespawnPos(NiPoint3(7.0f, 8.0f, 9.0f));
	const auto saved = Save();
	EXPECT_EQ(saved, R"(<obj v="1"><mf hc="1" hs="2" t="3" l="4" lh="5" rh="6" es="7" ess="8" ms="9"/><char acct="1" cc="10" gm="0" ls="0" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" lrx="7" lry="8" lrz="9" lrrx="0" lrry="0" lrrz="0" lrrw="1" rpt="0" lrid="0" time="*" stime="*"><vl><l id="1000" cid="0"/></vl><ue><e id="115"/><e id="383"/><e id="115"/></ue><zs/></char><flag><f id="10" v="1024"/><f id="140" v="1099511627776"/><f id="0" v="4"/><f id="3" v="11"/><s si="9001"/><s si="9050"/><f id="1" v="abc"/><f id="x" v="3"/></flag><res><r w="0" x="7" y="8" z="9"/><r w="1100" x="1.5" y="2.5" z="-3.5"/><r w="1200" x="4" y="5" z="6"/></res><mis><done/><cur/><ts/></mis></obj>)") << saved;

	// Loading what was saved and saving it again gives the same save. The flag buckets are written in the order of
	// their hash table, which depends on the order they were added in, so only the set of entries is the same there.
	Load(saved);
	EXPECT_EQ(WithSortedFlags(Save()), WithSortedFlags(saved));
}

TEST_F(PlayerStateSaveTests, NewCharacterFirstSave) {
	Load(NewCharacter);
	SetFlag(5, true);
	const auto saved = Save();
	EXPECT_EQ(saved, R"(<obj v="1"><mf hc="1" hs="2" hd="0" t="3" l="4" hdc="0" cd="5" lh="6" rh="7" es="8" ess="9" ms="10"/><char acct="1" cc="0" gm="0" ft="0" ls="0" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" lrid="0" time="*" stime="*"><vl><l id="1000" cid="0"/></vl><ue/><zs/></char><dest hm="4" hc="4" im="0" ic="0" am="0" ac="0" d="0"/><inv><bag/><items><in t="0"/></items></inv><lvl l="1" cv="7" sb="500"/><flag><f id="0" v="32"/></flag><res/><mis><done/><cur/><ts/></mis></obj>)") << saved;
	Load(saved);
	EXPECT_EQ(WithSortedFlags(Save()), WithSortedFlags(saved));
}

// A save without <flag>, <ue> or <res> gains them empty
TEST_F(PlayerStateSaveTests, SaveWithoutTheSections) {
	Load(R"(<obj v="1"><mf/><char cc="1"/></obj>)");
	const auto saved = Save();
	EXPECT_EQ(saved, R"(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1"><ue/><vl/><zs/></char><flag/><res/><mis><done/><cur/><ts/></mis></obj>)") << saved;
}

// A save without <mf>: the character component writes nothing of its own, the flags, emotes and checkpoints are kept
TEST_F(PlayerStateSaveTests, SaveWithoutTheMinifig) {
	Load(R"(<obj v="1"><char cc="1"><ue><e id="5"/></ue></char><flag><f id="0" v="1"/><s si="9001"/></flag><res><r w="1100" x="1" y="2" z="3"/></res></obj>)");
	const auto saved = Save();
	EXPECT_EQ(saved, R"(<obj v="1"><char cc="1" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" lzx="0" lzy="0" lzz="0" lzrx="0" lzry="0" lzrz="0" lzrw="1"><ue><e id="5"/></ue></char><flag><f id="0" v="1"/><s si="9001"/></flag><res><r w="1100" x="1" y="2" z="3"/></res><mis><done/><cur/><ts/></mis></obj>)") << saved;
}

// The session flags are cleared when the character is picked again at the character list; the others stay
TEST_F(PlayerStateSaveTests, SessionFlagsAreClearedAtTheNextLogin) {
	Load(R"(<obj v="1"><char cc="1"/><flag><s si="9001"/><f id="0" v="5"/><s si="9050"/><f id="1" v="abc"/></flag></obj>)");
	character->SetIsNewLogin();
	EXPECT_EQ(Print(character->GetXMLDoc()), R"(<obj v="1"><char cc="1"/><flag><f id="0" v="5"/><f id="1" v="abc"/></flag></obj>)");
}

namespace {
	// A save made in this world (map 1800, instance 2): where the player stood, facing a quarter turn
	const std::string SavedHere = std::string(R"(<obj v="1"><char cc="1" gm="0" lzx="12.5" lzy="-3.25" lzz="400" lzrx="0" lzry="0.7071" lzrz="0" lzrw="0.7071" lzid="132872" lwid="1800" tscene=""/></obj>)");
}

// Logging in again where the save was made starts at the saved position, not the zone's spawn point
TEST_F(PlayerStateSaveTests, LoginInTheSavedZoneKeepsThePosition) {
	Game::zoneManager->GetZoneMut()->SetSpawnPos(NiPoint3(100.0f, 200.0f, 300.0f));
	Load(SavedHere);
	auto* const physics = player->GetComponent<ControllablePhysicsComponent>();
	EXPECT_EQ(physics->GetPosition(), NiPoint3(12.5f, -3.25f, 400.0f));
	EXPECT_FLOAT_EQ(physics->GetRotation().y, 0.7071f);
	EXPECT_FLOAT_EQ(physics->GetRotation().w, 0.7071f);
}

// Coming from another zone (a launch, /testmap) starts at the zone's spawn point
TEST_F(PlayerStateSaveTests, LoginFromAnotherZoneStartsAtTheSpawnPoint) {
	Game::zoneManager->GetZoneMut()->SetSpawnPos(NiPoint3(100.0f, 200.0f, 300.0f));
	std::string fromElsewhere = SavedHere;
	fromElsewhere.replace(fromElsewhere.find(R"(lzid="132872" lwid="1800")"), 25, R"(lzid="132072" lwid="1000")");
	Load(fromElsewhere);
	EXPECT_EQ(player->GetComponent<ControllablePhysicsComponent>()->GetPosition(), NiPoint3(100.0f, 200.0f, 300.0f));
}

// Where the player moved to is saved with this zone, and the next login here starts there
TEST_F(PlayerStateSaveTests, MovedPositionRoundTrips) {
	Load(SavedHere);
	player->GetComponent<ControllablePhysicsComponent>()->SetPosition(NiPoint3(-7.0f, 8.5f, 9.0f));
	const auto saved = Save();
	EXPECT_NE(saved.find(R"(lzx="-7" lzy="8.5" lzz="9")"), std::string::npos) << saved;
	EXPECT_NE(saved.find(R"(lzid="132872")"), std::string::npos) << saved;
	EXPECT_NE(saved.find(R"(lwid="1800")"), std::string::npos) << saved;

	Game::zoneManager->GetZoneMut()->SetSpawnPos(NiPoint3(100.0f, 200.0f, 300.0f));
	Load(saved);
	EXPECT_EQ(player->GetComponent<ControllablePhysicsComponent>()->GetPosition(), NiPoint3(-7.0f, 8.5f, 9.0f));
	EXPECT_EQ(Save(), saved);
}

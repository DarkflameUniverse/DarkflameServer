// What the character component keeps of the player besides the character record: the unlocked emotes (<char><ue>)
// and what unlocking one tells the client, the world respawn checkpoints (<res>) and the name billboard.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "GameMessages.h"
#include "User.h"
#include "tinyxml2.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>
#include <string>

using namespace GameMessageTestUtils;

namespace {
	std::string Print(const tinyxml2::XMLDocument& doc) {
		tinyxml2::XMLPrinter printer(nullptr, true);
		doc.Print(&printer);
		return printer.CStr();
	}
}

class CharacterComponentStateTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000009LL;
	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	CharacterComponent* component{};

	void SetUp() override {
		SetUpDependencies();
		Game::zoneManager->LoadZone(LWOZONEID(1800, 0, 0));
		user = std::make_unique<User>(UNASSIGNED_SYSTEM_ADDRESS, "tester", "key");
		character = std::make_unique<Character>(1, user.get());
		player = std::make_unique<Entity>(PLAYER, info);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		component = player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
	}

	void TearDown() override {
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		user.reset();
		TearDownDependencies();
	}

	void Load(tinyxml2::XMLDocument& doc, const std::string& xml) {
		ASSERT_EQ(doc.Parse(xml.c_str()), tinyxml2::XML_SUCCESS);
		component->LoadFromSaveData(doc);
	}

	// Only <ue> and <res> of a save the component writes
	std::string Section(const std::string& xml, const std::string& name) {
		const auto begin = xml.find("<" + name);
		if (begin == std::string::npos) return "";
		const auto selfClosed = xml.find("/>", begin);
		const auto close = xml.find("</" + name + ">", begin);
		if (close == std::string::npos || selfClosed < xml.find(">", begin) + 1) return xml.substr(begin, selfClosed + 2 - begin);
		return xml.substr(begin, close + name.size() + 3 - begin);
	}
};

TEST_F(CharacterComponentStateTests, EmotesAreRead) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><mf/><char><ue><e id="115"/><e id="383"/></ue></char></obj>)");
	EXPECT_EQ(component->GetUnlockedEmotes(), (std::vector<int32_t>{ 115, 383 }));
}

// An emote unlocked twice stays twice; the order is kept
TEST_F(CharacterComponentStateTests, EmotesRoundTrip) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><mf/><char><ue><e id="383"/><e id="115"/><e id="383"/></ue></char></obj>)");
	component->WriteSaveData(doc);
	EXPECT_EQ(Section(Print(doc), "ue"), R"(<ue><e id="383"/><e id="115"/><e id="383"/></ue>)");
}

// A save from before any emote: none unlocked, and the save gains an empty <ue>
TEST_F(CharacterComponentStateTests, SaveWithoutEmotes) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><mf/><char/></obj>)");
	EXPECT_TRUE(component->GetUnlockedEmotes().empty());
	component->WriteSaveData(doc);
	EXPECT_EQ(Section(Print(doc), "ue"), "<ue/>");
}

// An entry whose id is not a number, or that has none, is kept as it was read (it used to become whatever was in
// memory)
TEST_F(CharacterComponentStateTests, OddEmoteEntriesAreKept) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><mf/><char><ue><e id="abc"/><e id="115"/><e/><x id="5"/></ue></char></obj>)");
	EXPECT_EQ(component->GetUnlockedEmotes(), (std::vector<int32_t>{ 115, 5 }));
	component->WriteSaveData(doc);
	EXPECT_EQ(Section(Print(doc), "ue"), R"(<ue><e id="115"/><e id="5"/><e id="abc"/><e/></ue>)");
}

// Unlocking an emote keeps it and tells the client it is no longer locked
TEST_F(CharacterComponentStateTests, UnlockEmote) {
	component->UnlockEmote(356);
	EXPECT_EQ(component->GetUnlockedEmotes(), (std::vector<int32_t>{ 356 }));
	const auto sent = SentGameMessages<GameMessages::SetEmoteLockState>(static_cast<dServerMock*>(Game::server)->GetSentPackets());
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].target, PLAYER);
	EXPECT_EQ(sent[0].emoteID, 356);
	EXPECT_FALSE(sent[0].bLock);
	EXPECT_EQ(static_cast<dServerMock*>(Game::server)->GetSentPackets()[0].sysAddr, ClientAddress());

	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj v="1"><mf/><char/></obj>)"), tinyxml2::XML_SUCCESS);
	component->WriteSaveData(doc);
	EXPECT_EQ(Section(Print(doc), "ue"), R"(<ue><e id="356"/></ue>)");
}

TEST_F(CharacterComponentStateTests, CheckpointsRoundTrip) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><mf/><char/><res><r w="1200" x="4" y="5" z="6"/><r w="1100" x="1.5" y="2.5" z="-3.5"/></res></obj>)");
	EXPECT_TRUE(component->HasBeenToWorld(1100));
	EXPECT_TRUE(component->HasBeenToWorld(1200));
	EXPECT_FALSE(component->HasBeenToWorld(1300));
	EXPECT_EQ(component->GetRespawnPoint(1100), NiPoint3(1.5f, 2.5f, -3.5f));
	EXPECT_EQ(component->GetRespawnPoint(1300), NiPoint3Constant::ZERO);

	component->SetRespawnPoint(1300, NiPoint3(7.0f, 8.0f, 9.0f));
	component->WriteSaveData(doc);
	const auto xml = Section(Print(doc), "res");
	EXPECT_EQ(xml, R"(<res><r w="1100" x="1.5" y="2.5" z="-3.5"/><r w="1200" x="4" y="5" z="6"/><r w="1300" x="7" y="8" z="9"/></res>)");

	// Loading what was written gives the same checkpoints; the list is replaced, not added to
	tinyxml2::XMLDocument again;
	Load(again, R"(<obj v="1"><mf/><char/><res><r w="1300" x="7" y="8" z="9"/></res></obj>)");
	EXPECT_FALSE(component->HasBeenToWorld(1100));
	EXPECT_EQ(component->GetRespawnPoint(1300), NiPoint3(7.0f, 8.0f, 9.0f));
}

// A world with more than one <r>: the last one read is the checkpoint (as before), the earlier ones are kept as read
// and written back first, so the next load takes the same one; the client never reads <res>
TEST_F(CharacterComponentStateTests, DuplicateCheckpointsAreKept) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><mf/><char/><res><r w="1200" x="4" y="5" z="6"/><r w="1100" x="1.50" y="2" z="3" q="1"/><r w="1200" x="7" y="8" z="9"/><r w="1100" x="10" y="11" z="12"/></res></obj>)");
	EXPECT_EQ(component->GetRespawnPoint(1200), NiPoint3(7.0f, 8.0f, 9.0f));
	EXPECT_EQ(component->GetRespawnPoint(1100), NiPoint3(10.0f, 11.0f, 12.0f));

	component->SetRespawnPoint(1100, NiPoint3(13.0f, 14.0f, 15.0f));
	component->WriteSaveData(doc);
	const auto xml = Section(Print(doc), "res");
	EXPECT_EQ(xml, R"(<res><r w="1200" x="4" y="5" z="6"/><r w="1100" x="1.50" y="2" z="3" q="1"/><r w="1100" x="13" y="14" z="15"/><r w="1200" x="7" y="8" z="9"/></res>)");

	// Reloading what was written: the same checkpoints, the same kept entries, the same save
	tinyxml2::XMLDocument again;
	Load(again, R"(<obj v="1"><mf/><char/>)" + xml + "</obj>");
	EXPECT_EQ(component->GetRespawnPoint(1100), NiPoint3(13.0f, 14.0f, 15.0f));
	EXPECT_EQ(component->GetRespawnPoint(1200), NiPoint3(7.0f, 8.0f, 9.0f));
	component->WriteSaveData(again);
	EXPECT_EQ(Section(Print(again), "res"), xml);
}

// A save from before respawn points has no <res>: no world was visited, and saving adds the empty element
TEST_F(CharacterComponentStateTests, SaveWithoutCheckpoints) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><mf/><char/></obj>)");
	EXPECT_FALSE(component->HasBeenToWorld(1100));
	component->WriteSaveData(doc);
	EXPECT_EQ(Section(Print(doc), "res"), "<res/>");
}

// The checkpoints of a save without <char> are kept (they used to be read only with a <char>, and the next save
// wrote an empty <res>)
TEST_F(CharacterComponentStateTests, CheckpointsOfASaveWithoutCharAreKept) {
	tinyxml2::XMLDocument doc;
	Load(doc, R"(<obj v="1"><res><r w="1100" x="1" y="2" z="3"/></res></obj>)");
	EXPECT_TRUE(component->HasBeenToWorld(1100));
}

// Reaching a respawn point makes it the checkpoint of the world the player is in
TEST_F(CharacterComponentStateTests, ReachingARespawnPointSetsTheCheckpoint) {
	const auto world = Game::zoneManager->GetZone()->GetWorldID();
	component->SetRespawnPos(NiPoint3(3.0f, 4.0f, 5.0f));
	EXPECT_TRUE(component->HasBeenToWorld(world));
	EXPECT_EQ(component->GetRespawnPoint(world), NiPoint3(3.0f, 4.0f, 5.0f));
}

// Turning the nameplate off tells every client; turning it on again makes the billboard for the others and hides it
// from the player's own client
TEST_F(CharacterComponentStateTests, BillboardToggle) {
	auto* const server = static_cast<dServerMock*>(Game::server);
	EXPECT_TRUE(component->GetBillboardVisible());
	component->SetBillboardVisible(true);
	EXPECT_TRUE(server->GetSentPackets().empty());

	component->SetBillboardVisible(false);
	EXPECT_FALSE(component->GetBillboardVisible());
	EXPECT_EQ(SentGameMessageIds(server->GetSentPackets()), (std::vector<MessageType::Game>{ MessageType::Game::SET_NAME_BILLBOARD_STATE }));
	EXPECT_TRUE(server->GetSentPackets()[0].broadcast);
	component->SetBillboardVisible(false);
	EXPECT_EQ(server->GetSentPackets().size(), 1u);

	server->ClearSentPackets();
	component->SetBillboardVisible(true);
	EXPECT_TRUE(component->GetBillboardVisible());
	EXPECT_EQ(SentGameMessageIds(server->GetSentPackets()), (std::vector<MessageType::Game>{ MessageType::Game::SET_NAME_BILLBOARD_STATE,
		MessageType::Game::SHOW_BILLBOARD_INTERACT_ICON, MessageType::Game::SET_NAME_BILLBOARD_STATE }));
	EXPECT_EQ(server->GetSentPackets()[2].sysAddr, ClientAddress());
	EXPECT_FALSE(server->GetSentPackets()[2].broadcast);
}

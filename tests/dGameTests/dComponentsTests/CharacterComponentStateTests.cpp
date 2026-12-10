// What the character component keeps of the player besides the character record: the unlocked emotes (<char><ue>)
// and what unlocking one tells the client.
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

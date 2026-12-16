// The message boxes of a shooting gallery. The client answers a box to the object the box was made for: the zone
// control for the ones the server's script showed (retry, exit: callbackClient), the cannon for the ones its own
// component shows (start and stop). The zone control's script passes the answers on to the cannon's script.
#include "GameDependencies.h"

#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "PacketTestUtils.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "ShootingGalleryComponent.h"
#include "ActivityMessages.h"
#include "ai/MINIGAME/SG_GF/SERVER/SGCannon.h"
#include "ai/MINIGAME/SG_GF/ZoneSGServer.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>

#include <algorithm>

class ShootingGalleryBoxTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID OTHER_PLAYER = 0x1000000000000002LL;
	static constexpr LWOOBJID ZONE_CONTROL = 0x3FFFFFFFFFFFELL;
	static constexpr LWOOBJID CANNON = 0x0000400000000040LL;
	static constexpr LWOOBJID NPC = 0x0000400000000041LL;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> otherPlayer;
	std::unique_ptr<Character> character;
	std::unique_ptr<Character> otherCharacter;
	std::unique_ptr<Entity> zoneControl;
	std::unique_ptr<Entity> cannon;
	std::unique_ptr<Entity> npc;
	ZoneSGServer zoneScript;
	SGCannon cannonScript;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), GameMessageTestUtils::ClientAddress());
		otherPlayer = std::make_unique<Entity>(OTHER_PLAYER, info);
		otherCharacter = std::make_unique<Character>(2, nullptr);
		otherPlayer->SetCharacter(otherCharacter.get());
		otherPlayer->AddComponent<CharacterComponent>(-1, otherCharacter.get(), GameMessageTestUtils::ClientAddress());
		info.lot = 999;
		zoneControl = std::make_unique<Entity>(ZONE_CONTROL, info);
		zoneControl->Initialize();
		zoneControl->AddComponent<ScriptComponent>(-1)->SetScript(&zoneScript);
		cannon = std::make_unique<Entity>(CANNON, info);
		cannon->Initialize();
		cannon->AddComponent<ShootingGalleryComponent>(-1);
		cannon->AddComponent<ScriptComponent>(-1)->SetScript(&cannonScript);
		npc = std::make_unique<Entity>(NPC, info);
		npc->Initialize();
		for (auto* const entity : { player.get(), otherPlayer.get(), zoneControl.get(), cannon.get(), npc.get() }) Game::entityManager->_addEntity(entity);
		// The zone knows its cannon and its player, and the cannon its player (as they are once the player is in)
		zoneScript.GetState(zoneControl.get()).cannonObject = CANNON;
		zoneScript.GetState(zoneControl.get()).activityPlayer = PLAYER;
		cannonScript.GetState(cannon.get()).activityPlayer = PLAYER;
	}

	void TearDown() override {
		for (const auto id : { PLAYER, OTHER_PLAYER, ZONE_CONTROL, CANNON, NPC }) Game::entityManager->_removeEntity(id);
		player->SetCharacter(nullptr);
		otherPlayer->SetCharacter(nullptr);
		npc.reset();
		cannon.reset();
		zoneControl.reset();
		otherPlayer.reset();
		player.reset();
		character.reset();
		otherCharacter.reset();
		TearDownDependencies();
	}

	// The client of `answerer` answers a box made for `target`
	static bool Answer(Entity& target, Entity& answerer, const std::u16string& identifier, const int32_t button) {
		GameMessages::MessageBoxRespond msg;
		msg.target = target.GetObjectID();
		msg.identifier = identifier;
		msg.iButton = button;
		GameMessages::MessageBoxRespondEvent event(msg);
		event.sysAddr = GameMessageTestUtils::ClientAddress();
		event.sender = &answerer;
		return target.HandleMsg(event);
	}

	bool Cleared() { return cannon->GetNetworkVar<bool>(u"Clear"); }
};

// The summary box: the cannon shows the retry box for the zone control to hear
TEST_F(ShootingGalleryBoxTests, TheSummaryBoxMakesTheRetryBox) {
	const auto sent = PacketTestUtils::Capture([&] { EXPECT_TRUE(Answer(*zoneControl, *player, u"Scoreboardinfo", 1)); });
	EXPECT_EQ(GameMessageTestUtils::SentGameMessageIds(sent), (std::vector{ MessageType::Game::DISPLAY_MESSAGE_BOX }));
}

// Only the player in the cannon is heard by it
TEST_F(ShootingGalleryBoxTests, AnotherPlayersAnswerIsNotHeard) {
	const auto sent = PacketTestUtils::Capture([&] { Answer(*zoneControl, *otherPlayer, u"Scoreboardinfo", 1); });
	EXPECT_TRUE(GameMessageTestUtils::SentGameMessageIds(sent).empty());
}

// The retry box answered yes (or the replay button) starts the game again; no does not
TEST_F(ShootingGalleryBoxTests, TheRetryBoxStartsTheGame) {
	EXPECT_FALSE(Cleared());
	Answer(*zoneControl, *player, u"Shooting_Gallery_Retry", 1);
	EXPECT_TRUE(Cleared());
}

TEST_F(ShootingGalleryBoxTests, TheReplayButtonStartsTheGame) {
	EXPECT_FALSE(Cleared());
	Answer(*zoneControl, *player, u"RePlay", 1);
	EXPECT_TRUE(Cleared());
}

// The help box closed (any button 0, or the first help's identifier) starts the game
TEST_F(ShootingGalleryBoxTests, ClosingTheHelpStartsTheGame) {
	Answer(*zoneControl, *player, u"SG1", 1);
	EXPECT_TRUE(Cleared());
}

TEST_F(ShootingGalleryBoxTests, AnotherPlayerCannotStartTheGame) {
	Answer(*zoneControl, *otherPlayer, u"Shooting_Gallery_Retry", 1);
	EXPECT_FALSE(Cleared());
}

// A box that nothing in the gallery takes does nothing
TEST_F(ShootingGalleryBoxTests, AnUnrelatedAnswerDoesNothing) {
	const auto sent = PacketTestUtils::Capture([&] { Answer(*zoneControl, *player, u"ActivityButton", 1); });
	EXPECT_FALSE(Cleared());
	EXPECT_TRUE(GameMessageTestUtils::SentGameMessageIds(sent).empty());
}

// The stop box (the client's own, answered to the cannon): the client then asks to leave itself, so the server
// takes the answer and sends nothing
TEST_F(ShootingGalleryBoxTests, TheStopBoxIsAnsweredToTheCannon) {
	const auto sent = PacketTestUtils::Capture([&] { EXPECT_TRUE(Answer(*cannon, *player, u"Shooting_Gallery_Stop", 1)); });
	EXPECT_TRUE(GameMessageTestUtils::SentGameMessageIds(sent).empty());
	EXPECT_FALSE(Cleared());
}

TEST_F(ShootingGalleryBoxTests, TheStartBoxIsAnsweredToTheCannon) {
	const auto sent = PacketTestUtils::Capture([&] { EXPECT_TRUE(Answer(*cannon, *player, u"Shooting_Gallery_Start", 1)); });
	EXPECT_TRUE(GameMessageTestUtils::SentGameMessageIds(sent).empty());
	EXPECT_FALSE(Cleared());
}

// A box answered to an object that is no gallery reaches no gallery: its zone control and cannon do not hear it
TEST_F(ShootingGalleryBoxTests, ABoxOfAnotherObjectIsNotTheGalleries) {
	const auto sent = PacketTestUtils::Capture([&] { Answer(*npc, *player, u"Shooting_Gallery_Retry", 1); });
	EXPECT_FALSE(Cleared());
	EXPECT_TRUE(GameMessageTestUtils::SentGameMessageIds(sent).empty());
}

// The exit box answered no (live: button -1) leaves the game as it is
TEST_F(ShootingGalleryBoxTests, TheExitBoxRefusedDoesNothing) {
	const auto sent = PacketTestUtils::Capture([&] { EXPECT_TRUE(Answer(*zoneControl, *player, u"Shooting_Gallery_Exit", -1)); });
	EXPECT_TRUE(GameMessageTestUtils::SentGameMessageIds(sent).empty());
}

// Another player's yes is not the player in the cannon's: nothing ends (the player's own yes sends them to their last
// zone, which needs the master server)
TEST_F(ShootingGalleryBoxTests, AnotherPlayersExitIsNotHeard) {
	const auto sent = PacketTestUtils::Capture([&] { Answer(*zoneControl, *otherPlayer, u"Shooting_Gallery_Exit", 1); });
	EXPECT_TRUE(GameMessageTestUtils::SentGameMessageIds(sent).empty());
}

// A quit in the middle of a game gives nothing (live's cannon script: its stop routine stores the score, updates the
// leaderboard, shows the summary and gives the reward models only when the game ended by itself): the score is not
// kept, no summary is shown, and the activity stops and lets the player go
TEST_F(ShootingGalleryBoxTests, QuittingMidGameGivesNothing) {
	auto& state = cannonScript.GetState(cannon.get());
	state.GameStarted = true;
	state.m_totalScore = 12345;
	state.rewards = { 10350 };
	// (no zone to go back to: the transfer would need a master server)
	player->SetCharacter(nullptr);

	GameMessages::RequestActivityExit msg;
	msg.target = CANNON;
	msg.bUserCancel = true;
	msg.userID = PLAYER;
	GameMessages::RequestActivityExitEvent event(msg);
	event.sysAddr = GameMessageTestUtils::ClientAddress();
	event.sender = player.get();
	cannonScript.OnRequestActivityExit(cannon.get(), event);

	EXPECT_EQ(state.Mym_totalScore, 0);
	EXPECT_TRUE(cannon->GetNetworkVar<std::u16string>(u"UI_Rewards").empty());
	EXPECT_FALSE(cannon->GetNetworkVar<bool>(u"Audio_Final_Wave_Done"));
	const auto ids = GameMessageTestUtils::SentGameMessageIds(static_cast<dServerMock*>(Game::server)->GetSentPackets());
	EXPECT_NE(std::find(ids.begin(), ids.end(), MessageType::Game::ACTIVITY_STOP), ids.end());
	EXPECT_NE(std::find(ids.begin(), ids.end(), MessageType::Game::ACTIVITY_EXIT), ids.end());
}

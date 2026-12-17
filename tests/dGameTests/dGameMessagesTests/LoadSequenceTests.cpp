#include "GameDependencies.h"
#include "GameMessageTestUtils.h"

#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "GameMessageHandler.h"
#include "Mail.h"
#include "MissionMessages.h"
#include "MovementMessages.h"
#include "User.h"
#include "WorldMigration.h"
#include "ZoneMessages.h"
#include "dZoneManager.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

// What the world sends while a player loads into a zone, compared with the live captures. The player's character
// component sends them, to its client.
class LoadSequenceTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID ZONE_CONTROL = 0x3FFF'FFFFFFFELL;

	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> zoneControl;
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
		zoneControl = std::make_unique<Entity>(ZONE_CONTROL, info);
	}

	void TearDown() override {
		zoneControl.reset();
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		user.reset();
		TearDownDependencies();
	}

	LWOMAPID World() const { return Game::zoneManager->GetZone()->GetWorldID(); }
};

// Live: PlayerReady to the player, then to the zone control object, both to the loading client only.
// Bytes: the live pair with the player ID replaced.
TEST_F(LoadSequenceTests, PlayerReadyGoesToThePlayerThenTheZoneControl) {
	const auto sent = Capture([&] { component->SendPlayerReady(zoneControl.get()); });
	ASSERT_EQ(sent.size(), 2u);
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 fd 01"), FromCapture(sent[0]));
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 fe ff ff ff ff 3f 00 00 fd 01"), FromCapture(sent[1]));
	for (const auto& packet : sent) {
		EXPECT_EQ(packet.sysAddr, ClientAddress());
		EXPECT_FALSE(packet.broadcast);
	}
}

TEST_F(LoadSequenceTests, PlayerReadyWithoutZoneControlGoesToThePlayerOnly) {
	const auto sent = Capture([&] { component->SendPlayerReady(nullptr); });
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 fd 01"), FromCapture(sent[0]));
}

// Live: ServerDoneLoadingAllObjects, then right after it the respawn checkpoint with a rotation. Bytes: a live pair
// from Avant Gardens Survival (a first load, so the spawn point) with the player ID replaced.
TEST_F(LoadSequenceTests, RespawnCheckpointFollowsDoneLoading) {
	const NiPoint3 spawn(35.218f, 365.7804f, -201.3283f);
	const NiQuaternion facing(0.7015f, 0.0f, -0.7126f, 0.0f);
	const auto sent = Capture([&] { component->SendDoneLoading(spawn, facing); });
	ASSERT_EQ(sent.size(), 2u);
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 6a 06"), FromCapture(sent[0]));
	EXPECT_PACKET_EQ(FromHex(
		"53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 10 05 3b df 0c 42 e4 e3 b6 43 0b 54 49 c3 c0 ca 99 9f 80 00 00 00 "
		"7a 36 1b 5f 80 00 00 00 00", 369), FromCapture(sent[1]));
	for (const auto& packet : sent) {
		EXPECT_EQ(packet.sysAddr, ClientAddress());
		EXPECT_FALSE(packet.broadcast);
	}
}

// A saved checkpoint wins over where the player loaded in; DLU keeps no rotation for it.
TEST_F(LoadSequenceTests, SavedCheckpointIsSentUnrotated) {
	const NiPoint3 saved(100.0f, 200.0f, 300.0f);
	component->SetRespawnPoint(World(), saved);
	const auto sent = Capture([&] { component->SendDoneLoading(NiPoint3(1.0f, 2.0f, 3.0f), NiQuaternion(0.7015f, 0.0f, -0.7126f, 0.0f)); });
	const auto checkpoints = SentGameMessages<GameMessages::PlayerReachedRespawnCheckpoint>(sent);
	ASSERT_EQ(checkpoints.size(), 1u);
	EXPECT_EQ(checkpoints[0].pos, saved);
	EXPECT_EQ(checkpoints[0].rot, QuatUtils::IDENTITY);
}

// Unread mail is announced during the load without the client asking, one NewMail notice per unread mail (oldest
// first, a count of 1 each, as live sent two notices for two mails); nothing is sent without unread mail.
TEST_F(LoadSequenceTests, UnreadMailIsAnnouncedOnLoad) {
	EXPECT_TRUE(Mail::UnreadMailNotices({}, PLAYER).empty());

	MailInfo read;
	read.id = 1;
	read.wasRead = true;
	MailInfo newer;
	newer.id = 9;
	newer.itemLOT = 0;
	newer.itemCount = 1;
	MailInfo older;
	older.id = 4;
	older.itemID = 0x1000000000000123;
	older.itemLOT = 3038;
	older.itemCount = 100;
	const auto notices = Mail::UnreadMailNotices({ read, newer, older }, PLAYER);
	ASSERT_EQ(notices.size(), 2u);
	EXPECT_EQ(notices[0].mailID, 4u);
	EXPECT_EQ(notices[0].attachmentLOT, 3038);
	EXPECT_EQ(notices[1].mailID, 9u);
	EXPECT_EQ(notices[1].attachmentLOT, LOT_NULL);
	for (const auto& notice : notices) {
		EXPECT_EQ(notice.status, Mail::eNotificationResponse::NewMail);
		EXPECT_EQ(notice.receiverID, PLAYER);
		EXPECT_EQ(notice.mailCount, 1u);
	}
}

// Live, right before TRANSFER_TO_WORLD on a rocket launch to Nimbus Station (spawn point MedPropLand): flag 32 on,
// TransferToZone, TransferToZoneCheckedIM, flag 32 off, all to the launching client. Bytes: live with the player ID
// replaced (the live UpdatePlayerStatistic between the first two is left out).
TEST_F(LoadSequenceTests, ZoneTransferNoticeMatchesLive) {
	character->SetTargetScene("MedPropLand");
	const auto sent = Capture([&] { component->SendZoneTransferNotice(1200, 0); });
	ASSERT_EQ(sent.size(), 4u);
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 d8 01 90 00 00 00 00", 177), FromCapture(sent[0]));
	EXPECT_PACKET_EQ(FromHex(
		"53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 04 02 80 05 80 00 00 26 80 32 80 32 00 28 00 39 00 37 80 38 00 "
		"26 00 30 80 37 00 32 00 00 6c 01 00", 386), FromCapture(sent[1]));
	EXPECT_PACKET_EQ(FromHex(
		"53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 05 02 00 05 80 00 00 26 80 32 80 32 00 28 00 39 00 37 80 38 00 "
		"26 00 30 80 37 00 32 00 00 6c 01 00", 386), FromCapture(sent[2]));
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 d8 01 10 00 00 00 00", 177), FromCapture(sent[3]));
	for (const auto& packet : sent) {
		EXPECT_EQ(packet.sysAddr, ClientAddress());
		EXPECT_FALSE(packet.broadcast);
	}
}

// A property launch carries the clone; the messages read back to what was sent.
TEST_F(LoadSequenceTests, ZoneTransferCarriesThePropertyClone) {
	const auto sent = Capture([&] { component->SendZoneTransferNotice(1250, 545173); });
	const auto transfers = SentGameMessages<GameMessages::TransferToZone>(sent);
	const auto checked = SentGameMessages<GameMessages::TransferToZoneCheckedIM>(sent);
	ASSERT_EQ(transfers.size(), 1u);
	ASSERT_EQ(checked.size(), 1u);
	EXPECT_TRUE(transfers[0].bCheckTransferAllowed);
	EXPECT_EQ(transfers[0].cloneID, 545173u);
	EXPECT_EQ(transfers[0].zoneID, 1250);
	EXPECT_FALSE(checked[0].bIsThereaQueue);
	EXPECT_EQ(checked[0].cloneID, 545173u);
	EXPECT_TRUE(transfers[0].spawnPoint.empty());
	EXPECT_TRUE(checked[0].spawnPoint.empty());
	RoundTrip(transfers[0]);
	RoundTrip(checked[0]);
	ExpectTruncatedFails(transfers[0]);
}

// A checkpoint saved for another world is not this one's: the player respawns where they loaded in, facing as they did
TEST_F(LoadSequenceTests, AnotherWorldsCheckpointIsNotUsed) {
	component->SetRespawnPoint(World() + 1, NiPoint3(100.0f, 200.0f, 300.0f));
	const NiPoint3 spawn(1.0f, 2.0f, 3.0f);
	const NiQuaternion facing(0.7015f, 0.0f, -0.7126f, 0.0f);
	const auto sent = Capture([&] { component->SendDoneLoading(spawn, facing); });
	const auto checkpoints = SentGameMessages<GameMessages::PlayerReachedRespawnCheckpoint>(sent);
	ASSERT_EQ(checkpoints.size(), 1u);
	EXPECT_EQ(checkpoints[0].pos, spawn);
	EXPECT_EQ(checkpoints[0].rot, facing);
	RoundTrip(checkpoints[0]);
}

// The spawn point of a launch is the character's target scene, in both transfer messages; they read back as sent
TEST_F(LoadSequenceTests, ZoneTransferSpawnPointIsTheTargetScene) {
	character->SetTargetScene("MedPropLand");
	const auto sent = Capture([&] { component->SendZoneTransferNotice(1200, 0); });
	const auto flags = SentGameMessages<GameMessages::NotifyClientFlagChange>(sent);
	const auto transfers = SentGameMessages<GameMessages::TransferToZone>(sent);
	const auto checked = SentGameMessages<GameMessages::TransferToZoneCheckedIM>(sent);
	ASSERT_EQ(flags.size(), 2u);
	ASSERT_EQ(transfers.size(), 1u);
	ASSERT_EQ(checked.size(), 1u);
	EXPECT_TRUE(flags[0].bFlag);
	EXPECT_FALSE(flags[1].bFlag);
	EXPECT_EQ(transfers[0].spawnPoint, u"MedPropLand");
	EXPECT_EQ(checked[0].spawnPoint, u"MedPropLand");
	EXPECT_EQ(transfers[0].target, PLAYER);
	RoundTrip(flags[0]);
	RoundTrip(transfers[0]);
	RoundTrip(checked[0]);
}

// A seamless arrival's fallback hands on the PlayerLoaded the client would send: it reads as one, naming the player
TEST_F(LoadSequenceTests, TheSeamlessArrivalFallbackReadsAsTheClientsPlayerLoaded) {
	GameMessages::PlayerLoaded sent;
	sent.playerID = PLAYER;
	RakNet::BitStream stream;
	sent.Serialize(stream);
	auto msg = GameMessageHandler::CreateReceived(MessageType::Game::PLAYER_LOADED);
	ASSERT_NE(msg, nullptr);
	ASSERT_TRUE(msg->Deserialize(stream));
	auto* const loaded = dynamic_cast<GameMessages::PlayerLoaded*>(msg.get());
	ASSERT_NE(loaded, nullptr);
	EXPECT_EQ(loaded->playerID, PLAYER);
	EXPECT_EQ(stream.GetNumberOfUnreadBits(), 0u);
}

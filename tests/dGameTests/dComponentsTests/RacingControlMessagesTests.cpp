#include "GameDependencies.h"
#include "GameMessages.h"
#include "RacingControlComponent.h"
#include "RacingMessages.h"
#include "ActivityMessages.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "dGameMessagesTests/Legacy/RacingMessagesLegacy.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

// The messages a race sends at its start, a racer's finish and a racer's exit, in live's order and to live's
// receivers (live captures of Nimbus Station and Dragonmaw races).
class RacingControlMessagesTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID raceID = 70368744177662;
	static constexpr LWOOBJID playerID = 1152921510436607007;
	static constexpr LWOOBJID vehicleID = 288300744896007686;

	RacingPlayerInfo player{};

	void SetUp() override {
		SetUpDependencies();
		player.playerID = playerID;
		player.vehicleID = vehicleID;
	}

	void TearDown() override {
		TearDownDependencies();
	}

	const std::vector<CapturedPacket>& Sent() {
		return static_cast<dServerMock*>(Game::server)->GetSentPackets();
	}
};

TEST_F(RacingControlMessagesTests, FinishingLocksTheRacersVehicleOnTheirClient) {
	RacingControlComponent::SendPlayerFinished(raceID, player, ClientAddress());
	const auto& sent = Sent();
	ASSERT_GE(sent.size(), 1u);
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	EXPECT_FALSE(sent[0].broadcast);
	const auto locks = SentGameMessages<GameMessages::VehicleLockInput>(sent);
	ASSERT_EQ(locks.size(), 1u);
	EXPECT_EQ(locks[0].target, vehicleID);
	EXPECT_FALSE(locks[0].bLockWheels);
	EXPECT_EQ(StructPacket(locks[0]).bytes, FromHex("5305000c0000000006ce010000400004ce0400").bytes);
}

// Then everyone hears the leaderboard changed for the finisher, four times (live: event 6, single client = the
// finisher, four in a row for each of the finishers in the Nimbus Station capture)
TEST_F(RacingControlMessagesTests, FinishingTellsEveryoneTheLeaderboardChanged) {
	RacingControlComponent::SendPlayerFinished(raceID, player, ClientAddress());
	const auto& sent = Sent();
	// Live: the lock, then four identical notices back to back
	ASSERT_EQ(GameMessageTestUtils::SentGameMessageIds(sent),
		(std::vector{ MessageType::Game::VEHICLE_LOCK_INPUT, MessageType::Game::NOTIFY_RACING_CLIENT,
			MessageType::Game::NOTIFY_RACING_CLIENT, MessageType::Game::NOTIFY_RACING_CLIENT,
			MessageType::Game::NOTIFY_RACING_CLIENT }));
	const auto notices = SentGameMessages<GameMessages::NotifyRacingClient>(sent);
	ASSERT_EQ(notices.size(), 4u);
	for (size_t i = 0; i < notices.size(); i++) {
		EXPECT_TRUE(sent[i + 1].broadcast);
		EXPECT_EQ(StructPacket(notices[i]).bytes,
			FromHex("5305000c00000000feffffffff3f00006e0583000000000000000000000000000000000000000f8a3dad8080000800").bytes);
	}
}

// Leaving: EXIT for the racer, then REMOVE_PLAYER for everyone with the racer as the object; live sent param1 1 for
// racers that had finished
TEST_F(RacingControlMessagesTests, ExitingRemovesTheRacerFromEveryClientsRace) {
	// The live packet's racer
	player.playerID = 1152921510069476995;
	player.finished = 2;
	RacingControlComponent::SendPlayerExit(raceID, player);
	const auto notices = SentGameMessages<GameMessages::NotifyRacingClient>(Sent());
	ASSERT_EQ(notices.size(), 2u);
	EXPECT_EQ(notices[0].eventType, eRacingClientNotificationType::EXIT);
	EXPECT_EQ(notices[0].singleClient, player.playerID);
	EXPECT_EQ(notices[1].eventType, eRacingClientNotificationType::REMOVE_PLAYER);
	EXPECT_EQ(StructPacket(notices[1]).bytes,
		FromHex("5305000c00000000feffffffff3f00006e058280000000800000418f4ca28080000800000000000000000000000000").bytes);
}

TEST_F(RacingControlMessagesTests, ARacerLeavingBeforeTheFinishHasNoFinalRank) {
	RacingControlComponent::SendPlayerExit(raceID, player);
	const auto notices = SentGameMessages<GameMessages::NotifyRacingClient>(Sent());
	ASSERT_EQ(notices.size(), 2u);
	EXPECT_EQ(notices[1].param1, 0);
	EXPECT_EQ(notices[1].paramObj, playerID);
	EXPECT_EQ(notices[1].singleClient, LWOOBJID_EMPTY);
}

// The start: ActivityStart to everyone first, then the racer's own vehicle unlocked on the racer's client only (live
// sent bLockWheels set, the message's default; the client ignores it on an unlock)
TEST_F(RacingControlMessagesTests, TheStartUnlocksEachVehicleForItsDriver) {
	RacingControlComponent::SendRaceStart(raceID, { { vehicleID, ClientAddress() } });
	const auto& sent = Sent();
	ASSERT_EQ(GameMessageTestUtils::SentGameMessageIds(sent),
		(std::vector{ MessageType::Game::ACTIVITY_START, MessageType::Game::VEHICLE_UNLOCK_INPUT }));
	EXPECT_TRUE(sent[0].broadcast);
	EXPECT_FALSE(sent[1].broadcast);
	EXPECT_EQ(sent[1].sysAddr, ClientAddress());
	EXPECT_EQ(FromCapture(sent[0]).bytes, FromHex("5305000c00000000feffffffff3f00009701").bytes);
	EXPECT_EQ(FromCapture(sent[1]).bytes, FromHex("5305000c0000000006ce010000400004cf0480").bytes);
}

// A car being ready: every client hears the racer and their vehicle are loaded, then the vehicle gets its race (live
// Dragonmaw race; RacingPlayerLoaded came at car load, before the racer's RacingClientReady)
TEST_F(RacingControlMessagesTests, ACarBeingReadyTellsEveryoneTheRacerIsLoaded) {
	static constexpr LWOOBJID livePlayer = 1152921509091422791;
	static constexpr LWOOBJID liveVehicle = 288300744895890182;
	RacingControlComponent::SendVehicleLoaded(raceID, livePlayer, liveVehicle);
	const auto& sent = Sent();
	// No VehicleSetWheelLockState: live only ever had the client send it
	ASSERT_EQ(SentGameMessageIds(sent),
		(std::vector{ MessageType::Game::RACING_PLAYER_LOADED, MessageType::Game::NOTIFY_VEHICLE_OF_RACING_OBJECT }));
	EXPECT_TRUE(sent[0].broadcast);
	EXPECT_TRUE(sent[1].broadcast);
	EXPECT_EQ(FromCapture(sent[0]).bytes, FromHex("5305000c00000000feffffffff3f0000700547324d0b010000100603000000400004").bytes);
	EXPECT_EQ(FromCapture(sent[1]).bytes, FromHex("5305000c000000000603000000400004fc04ff7fffffff9f800000").bytes);
}

// Every racer ready: only the countdown notice goes out (live: ACTIVITY_START, single client 0, and no reset of any
// car until one is smashed)
TEST_F(RacingControlMessagesTests, TheCountdownStartsWithoutResettingAnyCar) {
	RacingControlComponent::SendCountdownStart(raceID);
	const auto& sent = Sent();
	ASSERT_EQ(SentGameMessageIds(sent), (std::vector{ MessageType::Game::NOTIFY_RACING_CLIENT }));
	EXPECT_TRUE(sent[0].broadcast);
	EXPECT_EQ(FromCapture(sent[0]).bytes,
		FromHex("5305000c00000000feffffffff3f00006e058080000000000000000000000000000000000000000000000000000000").bytes);
}

// A racer back at their last reset point, as the server sent at car load and at the countdown when racing worked: the
// reset info, then the reset, both to every client, written as that server wrote them
TEST_F(RacingControlMessagesTests, AResetToTheStartIsTheResetInfoThenTheReset) {
	player.respawnPosition = NiPoint3(-18.7f, 238.25f, -18.5f);
	RacingControlComponent::SendResetInfo(raceID, player);
	RacingControlComponent::SendResetToLastReset(raceID, playerID);
	const auto sent = Sent();
	ASSERT_EQ(SentGameMessageIds(sent),
		(std::vector{ MessageType::Game::RACING_SET_PLAYER_RESET_INFO, MessageType::Game::RACING_RESET_PLAYER_TO_LAST_RESET }));
	EXPECT_TRUE(sent[0].broadcast);
	EXPECT_TRUE(sent[1].broadcast);

	// The earlier server's functions (the first packet each sent)
	auto* const server = static_cast<dServerMock*>(Game::server);
	server->ClearSentPackets();
	LegacyGameMessages::SendRacingSetPlayerResetInfo(raceID, 0, 0, playerID, player.respawnPosition, 1, UNASSIGNED_SYSTEM_ADDRESS);
	ASSERT_FALSE(Sent().empty());
	EXPECT_EQ(FromCapture(sent[0]).bytes, FromCapture(Sent()[0]).bytes);
	server->ClearSentPackets();
	LegacyGameMessages::SendRacingResetPlayerToLastReset(raceID, playerID, UNASSIGNED_SYSTEM_ADDRESS);
	ASSERT_FALSE(Sent().empty());
	EXPECT_EQ(FromCapture(sent[1]).bytes, FromCapture(Sent()[0]).bytes);
}

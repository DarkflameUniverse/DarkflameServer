#include "GameDependencies.h"
#include "GameMessages.h"
#include "RacingControlComponent.h"
#include "RacingMessages.h"
#include "ActivityMessages.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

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
	RacingControlComponent::SendPlayerFinished(player, ClientAddress());
	const auto& sent = Sent();
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].sysAddr, ClientAddress());
	EXPECT_FALSE(sent[0].broadcast);
	const auto locks = SentGameMessages<GameMessages::VehicleLockInput>(sent);
	ASSERT_EQ(locks.size(), 1u);
	EXPECT_EQ(locks[0].target, vehicleID);
	EXPECT_FALSE(locks[0].bLockWheels);
	EXPECT_EQ(StructPacket(locks[0]).bytes, FromHex("5305000c0000000006ce010000400004ce0400").bytes);
}

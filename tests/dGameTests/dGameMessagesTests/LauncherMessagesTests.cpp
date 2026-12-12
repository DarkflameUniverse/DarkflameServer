// The projectile launcher's (roller's) messages, as the client writes and reads them: UseLauncher, StartLauncher,
// StopLauncher and SetActiveProjectileSkill from the server, UpdateProjectileLauncherRotation from the user's client.
#include "ActivityMessages.h"
#include "GameDependencies.h"
#include "GameMessageTestUtils.h"
#include "BitStreamUtils.h"
#include "MessageType/Client.h"
#include "ServiceType.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

namespace {
	std::string Bits(const RakNet::BitStream& stream) {
		std::string bits;
		for (uint32_t i = 0; i < stream.GetNumberOfBitsUsed(); ++i) bits += (stream.GetData()[i / 8] & (0x80 >> (i % 8))) ? '1' : '0';
		return bits;
	}

	template<typename T>
	std::string WrittenBits(const T& msg) {
		RakNet::BitStream bitStream;
		msg.Serialize(bitStream);
		return Bits(bitStream);
	}

	// Each payload cut short must fail to read
	template<typename T>
	void ExpectShortPayloadsFail(const T& msg) {
		RakNet::BitStream full;
		msg.Serialize(full);
		const auto bits = full.GetNumberOfBitsUsed();
		ASSERT_GT(bits, 0u);
		for (const uint32_t cut : { 0u, bits / 2, bits - 1 }) {
			RakNet::BitStream partial;
			if (cut > 0) partial.WriteBits(full.GetData(), cut, false);
			T copy;
			EXPECT_FALSE(copy.Deserialize(partial)) << "cut at " << cut << " of " << bits << " bits";
		}
	}
}

class LauncherMessagesTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(LauncherMessagesTests, MessageIds) {
	EXPECT_EQ(GameMessages::UseLauncher().msgId, MessageType::Game::USE_LAUNCHER);
	EXPECT_EQ(static_cast<int32_t>(MessageType::Game::USE_LAUNCHER), 1704);
	EXPECT_EQ(static_cast<int32_t>(MessageType::Game::START_LAUNCHER), 1705);
	EXPECT_EQ(static_cast<int32_t>(MessageType::Game::STOP_LAUNCHER), 1706);
	EXPECT_EQ(static_cast<int32_t>(MessageType::Game::SET_ACTIVE_PROJECTILE_SKILL), 573);
	EXPECT_EQ(static_cast<int32_t>(MessageType::Game::UPDATE_PROJECTILE_LAUNCHER_ROTATION), 1750);
}

// The user: a flag, then the 64 bit ID when there is one
TEST_F(LauncherMessagesTests, UseLauncherBytes) {
	GameMessages::UseLauncher none;
	EXPECT_EQ(WrittenBits(none), "0");
	EXPECT_EQ(RoundTrip(none).userID, LWOOBJID_EMPTY);

	GameMessages::UseLauncher use;
	use.userID = 0x0102030405060708LL;
	RakNet::BitStream expected;
	expected.Write1();
	expected.Write<LWOOBJID>(0x0102030405060708LL);
	EXPECT_EQ(WrittenBits(use), Bits(expected));
	EXPECT_EQ(RoundTrip(use).userID, 0x0102030405060708LL);
	ExpectShortPayloadsFail(use);
}

// No payload: only the target and the message ID
TEST_F(LauncherMessagesTests, StartLauncherHasNoPayload) {
	GameMessages::StartLauncher start;
	start.target = 0x1000000000000001LL;
	EXPECT_EQ(WrittenBits(start), "");
	RakNet::BitStream expected;
	LUBitStream(ServiceType::CLIENT, MessageType::Client::GAME_MSG).WriteHeader(expected);
	expected.Write<LWOOBJID>(0x1000000000000001LL);
	expected.Write(MessageType::Game::START_LAUNCHER);
	EXPECT_PACKET_EQ(StructPacket(start), FromBitStream(expected));
}

// Two bits: exit, then user cancel
TEST_F(LauncherMessagesTests, StopLauncherBytes) {
	for (const bool exit : { false, true }) {
		for (const bool cancel : { false, true }) {
			GameMessages::StopLauncher stop;
			stop.bExit = exit;
			stop.bUserCancel = cancel;
			EXPECT_EQ(WrittenBits(stop), std::string(exit ? "1" : "0") + (cancel ? "1" : "0"));
			const auto copy = RoundTrip(stop);
			EXPECT_EQ(copy.bExit, exit);
			EXPECT_EQ(copy.bUserCancel, cancel);
		}
	}
	GameMessages::StopLauncher stop;
	stop.bExit = true;
	ExpectShortPayloadsFail(stop);
}

// The skill as a 32 bit integer
TEST_F(LauncherMessagesTests, SetActiveProjectileSkillBytes) {
	GameMessages::SetActiveProjectileSkill skill;
	skill.skillID = 1655;
	RakNet::BitStream expected;
	expected.Write<int32_t>(1655);
	EXPECT_EQ(WrittenBits(skill), Bits(expected));
	EXPECT_EQ(RoundTrip(skill).skillID, 1655);
	ExpectShortPayloadsFail(skill);
}

// The angle, the facing and the muzzle position, floats in that order
TEST_F(LauncherMessagesTests, UpdateProjectileLauncherRotationBytes) {
	GameMessages::UpdateProjectileLauncherRotation rotation;
	rotation.angle = 0.5f;
	rotation.facing = NiPoint3(1.0f, 2.0f, 3.0f);
	rotation.muzzlePos = NiPoint3(-4.0f, 5.5f, 6.25f);
	RakNet::BitStream expected;
	for (const float value : { 0.5f, 1.0f, 2.0f, 3.0f, -4.0f, 5.5f, 6.25f }) expected.Write(value);
	EXPECT_EQ(WrittenBits(rotation), Bits(expected));
	const auto copy = RoundTrip(rotation);
	EXPECT_EQ(copy.angle, 0.5f);
	EXPECT_EQ(copy.facing, rotation.facing);
	EXPECT_EQ(copy.muzzlePos, rotation.muzzlePos);
	ExpectShortPayloadsFail(rotation);
}

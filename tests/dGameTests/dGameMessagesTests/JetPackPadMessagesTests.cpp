// The jetpack pad's messages, as the client writes and reads them: AddPlayerJetPackPad, JetPackPadEntered,
// CanUseJetPack and TurnOffJetPack from the server, JetPackFlying from the user's client.
#include "GameDependencies.h"
#include "GameMessageTestUtils.h"
#include "MovementMessages.h"

#include <gtest/gtest.h>

namespace {
	constexpr LWOOBJID PAD = 0x0102030405060708LL;
	constexpr LWOOBJID PLAYER = 0x1000000000000001LL;

	template<typename T>
	void Write(const T& msg, RakNet::BitStream& bitStream) {
		msg.Serialize(bitStream);
	}

	template<typename T>
	uint32_t WrittenBits(const T& msg) {
		RakNet::BitStream bitStream;
		msg.Serialize(bitStream);
		return bitStream.GetNumberOfBitsUsed();
	}

	// The same bits, written field by field as the client does
	void ExpectSameBits(RakNet::BitStream& actual, RakNet::BitStream& expected) {
		ASSERT_EQ(actual.GetNumberOfBitsUsed(), expected.GetNumberOfBitsUsed());
		EXPECT_EQ(0, memcmp(actual.GetData(), expected.GetData(), actual.GetNumberOfBytesUsed()));
	}

	template<typename T>
	void ExpectShortPayloadsFail(const T& msg) {
		RakNet::BitStream full;
		Write(msg, full);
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

class JetPackPadMessagesTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(JetPackPadMessagesTests, MessageIds) {
	EXPECT_EQ(static_cast<int32_t>(GameMessages::CanUseJetPack().msgId), 1707);
	EXPECT_EQ(static_cast<int32_t>(GameMessages::TurnOffJetPack().msgId), 1709);
	EXPECT_EQ(static_cast<int32_t>(GameMessages::AddPlayerJetPackPad().msgId), 1710);
	EXPECT_EQ(static_cast<int32_t>(GameMessages::JetPackPadEntered().msgId), 1713);
	EXPECT_EQ(static_cast<int32_t>(GameMessages::JetPackFlying().msgId), 1731);
}

// The player: always the 64 bit ID, no flag
TEST_F(JetPackPadMessagesTests, AddPlayerJetPackPadBytes) {
	GameMessages::AddPlayerJetPackPad msg;
	msg.playerID = PLAYER;
	RakNet::BitStream actual;
	Write(msg, actual);
	RakNet::BitStream expected;
	expected.Write<LWOOBJID>(PLAYER);
	ExpectSameBits(actual, expected);

	GameMessages::AddPlayerJetPackPad read;
	ASSERT_TRUE(read.Deserialize(actual));
	EXPECT_EQ(read.playerID, PLAYER);
	ExpectShortPayloadsFail(msg);
}

// The pad, then the player: each a flag, then the 64 bit ID when there is one
TEST_F(JetPackPadMessagesTests, JetPackPadEnteredBytes) {
	GameMessages::JetPackPadEntered msg;
	msg.padID = PAD;
	msg.playerID = PLAYER;
	RakNet::BitStream actual;
	Write(msg, actual);
	RakNet::BitStream expected;
	expected.Write1();
	expected.Write<LWOOBJID>(PAD);
	expected.Write1();
	expected.Write<LWOOBJID>(PLAYER);
	ExpectSameBits(actual, expected);

	GameMessages::JetPackPadEntered read;
	ASSERT_TRUE(read.Deserialize(actual));
	EXPECT_EQ(read.padID, PAD);
	EXPECT_EQ(read.playerID, PLAYER);
	ExpectShortPayloadsFail(msg);

	GameMessages::JetPackPadEntered empty;
	EXPECT_EQ(WrittenBits(empty), 2u);
}

// The bit, then a flag and the owner when there is one
TEST_F(JetPackPadMessagesTests, CanUseJetPackBytes) {
	GameMessages::CanUseJetPack msg;
	msg.bCanUse = true;
	msg.ownerID = PAD;
	RakNet::BitStream actual;
	Write(msg, actual);
	RakNet::BitStream expected;
	expected.Write1();
	expected.Write1();
	expected.Write<LWOOBJID>(PAD);
	ExpectSameBits(actual, expected);

	GameMessages::CanUseJetPack read;
	ASSERT_TRUE(read.Deserialize(actual));
	EXPECT_TRUE(read.bCanUse);
	EXPECT_EQ(read.ownerID, PAD);
	ExpectShortPayloadsFail(msg);

	GameMessages::CanUseJetPack noOwner;
	EXPECT_EQ(WrittenBits(noOwner), 2u);
}

TEST_F(JetPackPadMessagesTests, TurnOffJetPackHasNoPayload) {
	EXPECT_EQ(WrittenBits(GameMessages::TurnOffJetPack()), 0u);
}

TEST_F(JetPackPadMessagesTests, JetPackFlyingBytes) {
	RakNet::BitStream fromClient;
	fromClient.Write1();
	GameMessages::JetPackFlying read;
	ASSERT_TRUE(read.Deserialize(fromClient));
	EXPECT_TRUE(read.bFlying);
	RakNet::BitStream empty;
	EXPECT_FALSE(GameMessages::JetPackFlying().Deserialize(empty));
}

#include "ActivityMessages.h"
#include <cstring>
#include "GameDependencies.h"
#include "GameMessageTestUtils.h"
#include "Legacy/ActivityMessagesLegacy.h"

#include <array>
#include <cmath>
#include <functional>
#include <limits>

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

class ActivityMessagesTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(ActivityMessagesTests, NoPayloadMessagesMatchLegacy) {
	for (const auto target : g_Targets) {
		GameMessages::ActivityEnter enter;
		enter.target = target;
		ExpectSameAsLegacy([&](const SystemAddress& a) { LegacyGameMessages::SendActivityEnter(target, a); }, enter);

		GameMessages::ActivityStart start;
		start.target = target;
		ExpectSameAsLegacy([&](const SystemAddress& a) { LegacyGameMessages::SendActivityStart(target, a); }, start);

		GameMessages::ActivityExit exit;
		exit.target = target;
		ExpectSameAsLegacy([&](const SystemAddress& a) { LegacyGameMessages::SendActivityExit(target, a); }, exit);
	}
}

TEST_F(ActivityMessagesTests, ActivityStopMatchesLegacy) {
	for (const auto target : g_Targets) {
		for (const bool bExit : { false, true }) {
			for (const bool bUserCancel : { false, true }) {
				GameMessages::ActivityStop msg;
				msg.target = target;
				msg.bExit = bExit;
				msg.bUserCancel = bUserCancel;
				ExpectSameAsLegacy([&](const SystemAddress& a) { LegacyGameMessages::SendActivityStop(target, bExit, bUserCancel, a); }, msg);

				const auto copy = RoundTrip(msg);
				EXPECT_EQ(copy.bExit, bExit);
				EXPECT_EQ(copy.bUserCancel, bUserCancel);
			}
		}
	}
}

TEST_F(ActivityMessagesTests, ActivityPauseMatchesLegacy) {
	for (const auto target : g_Targets) {
		for (const bool bPause : { false, true }) {
			GameMessages::ActivityPause msg;
			msg.target = target;
			msg.bPause = bPause;
			ExpectSameAsLegacy([&](const SystemAddress& a) { LegacyGameMessages::SendActivityPause(target, bPause, a); }, msg);
			EXPECT_EQ(RoundTrip(msg).bPause, bPause);
		}
	}
}

TEST_F(ActivityMessagesTests, StartActivityTimeMatchesLegacy) {
	for (const auto target : g_Targets) {
		for (const float startTime : { 0.0f, 30.0f, -1.5f, 1e-30f, std::numeric_limits<float>::max() }) {
			GameMessages::StartActivityTime msg;
			msg.target = target;
			msg.startTime = startTime;
			ExpectSameAsLegacy([&](const SystemAddress& a) { LegacyGameMessages::SendStartActivityTime(target, startTime, a); }, msg);
			EXPECT_EQ(RoundTrip(msg).startTime, startTime);
		}
	}
}

TEST_F(ActivityMessagesTests, RequestActivityEnterMatchesLegacy) {
	for (const auto target : g_Targets) {
		for (const bool bStart : { false, true }) {
			for (const LWOOBJID userID : g_Targets) {
				GameMessages::RequestActivityEnter msg;
				msg.target = target;
				msg.bStart = bStart;
				msg.userID = userID;
				ExpectSameAsLegacy([&](const SystemAddress& a) { LegacyGameMessages::SendRequestActivityEnter(target, a, bStart, userID); }, msg);

				const auto copy = RoundTrip(msg);
				EXPECT_EQ(copy.bStart, bStart);
				EXPECT_EQ(copy.userID, userID);
			}
		}
	}
}

TEST_F(ActivityMessagesTests, ShowActivityCountdownMatchesLegacy) {
	const std::u16string longName(300, u'é');
	for (const auto target : g_Targets) {
		for (const bool bPlayAdditionalSound : { false, true }) {
			for (const bool bPlayCountdownSound : { false, true }) {
				for (const std::u16string& sndName : { std::u16string(), std::u16string(u"sfx/minigame/countdown"), longName }) {
					for (const int32_t state : { 0, 3, -1 }) {
						GameMessages::ShowActivityCountdown msg;
						msg.target = target;
						msg.bPlayAdditionalSound = bPlayAdditionalSound;
						msg.bPlayCountdownSound = bPlayCountdownSound;
						msg.sndName = sndName;
						msg.stateToPlaySoundOn = state;
						ExpectSameAsLegacy([&](const SystemAddress& a) {
							LegacyGameMessages::SendShowActivityCountdown(target, bPlayAdditionalSound, bPlayCountdownSound, sndName, state, a);
							}, msg);

						const auto copy = RoundTrip(msg);
						EXPECT_EQ(copy.bPlayAdditionalSound, bPlayAdditionalSound);
						EXPECT_EQ(copy.bPlayCountdownSound, bPlayCountdownSound);
						EXPECT_EQ(copy.sndName, sndName);
						EXPECT_EQ(copy.stateToPlaySoundOn, state);
					}
				}
			}
		}
	}
}

// Independent of the legacy code: pins the layout against hand computed bytes.
TEST_F(ActivityMessagesTests, GoldenBytes) {
	// 53 | 05 00 (CLIENT) | 0c 00 00 00 (GAME_MSG) | 00 | target (LE i64) | msgId (LE u16) | payload
	GameMessages::ActivityStop stop;
	stop.target = 0x0102030405060708LL;
	stop.bExit = true;
	stop.bUserCancel = false;
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 08 07 06 05 04 03 02 01 98 01 80", 146), StructPacket(stop));

	GameMessages::StartActivityTime time;
	time.target = 0x0102030405060708LL;
	time.startTime = 1.5f;
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 08 07 06 05 04 03 02 01 40 02 00 00 c0 3f"), StructPacket(time));
}

TEST_F(ActivityMessagesTests, RequestActivityExitReadsLikeLegacy) {
	for (const bool bUserCancel : { false, true }) {
		for (const LWOOBJID userID : g_Targets) {
			RakNet::BitStream wire;
			wire.Write(bUserCancel);
			wire.Write(userID);

			RakNet::BitStream legacyStream(wire.GetData(), wire.GetNumberOfBytesUsed(), false);
			const auto legacy = LegacyGameMessages::ReadRequestActivityExit(legacyStream);

			RakNet::BitStream newStream(wire.GetData(), wire.GetNumberOfBytesUsed(), false);
			GameMessages::RequestActivityExit msg;
			ASSERT_TRUE(msg.Deserialize(newStream));

			EXPECT_EQ(msg.bUserCancel, legacy.canceled);
			// The legacy handler only read userID (and only acted) when the exit was a user cancel.
			if (legacy.canceled) EXPECT_EQ(msg.userID, legacy.player_id);

			RakNet::BitStream reserialized;
			msg.Serialize(reserialized);
			EXPECT_PACKET_EQ(FromBitStream(wire), FromBitStream(reserialized));
		}
	}

	RakNet::BitStream truncated;
	truncated.Write(true);
	GameMessages::RequestActivityExit msg;
	EXPECT_FALSE(msg.Deserialize(truncated));
}

// A choice build's window: bEnable then bFail, one bit each (ENABLE_ACTIVITY is 399)
TEST_F(ActivityMessagesTests, EnableActivityBytes) {
	GameMessages::EnableActivity enable;
	enable.target = 0x0102030405060708LL;
	enable.bEnable = true;
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 08 07 06 05 04 03 02 01 8f 01 80", 146), StructPacket(enable));

	for (const bool bEnable : { false, true }) {
		for (const bool bFail : { false, true }) {
			RakNet::BitStream wire;
			wire.Write(bEnable);
			wire.Write(bFail);
			GameMessages::EnableActivity read;
			ASSERT_TRUE(read.Deserialize(wire));
			EXPECT_EQ(read.bEnable, bEnable);
			EXPECT_EQ(read.bFail, bFail);
			RakNet::BitStream reserialized;
			read.Serialize(reserialized);
			EXPECT_PACKET_EQ(FromBitStream(wire), FromBitStream(reserialized));
		}
	}

	RakNet::BitStream truncated;
	truncated.Write(true);
	GameMessages::EnableActivity msg;
	EXPECT_FALSE(msg.Deserialize(truncated));
}

// A choice build's pick: the index (u32), then the user (i64) (CHOICE_BUILD_SELECTION_CONFIRMED is 1018)
TEST_F(ActivityMessagesTests, ChoiceBuildSelectionConfirmedBytes) {
	GameMessages::ChoiceBuildSelectionConfirmed confirmed;
	confirmed.target = 0x0102030405060708LL;
	confirmed.index = 2;
	confirmed.user = 0x1000000000000001LL;
	const auto packet = FromHex("53 05 00 0c 00 00 00 00 08 07 06 05 04 03 02 01 fa 03 02 00 00 00 01 00 00 00 00 00 00 10");
	EXPECT_PACKET_EQ(packet, StructPacket(confirmed));

	for (const LWOOBJID user : g_Targets) {
		RakNet::BitStream wire;
		wire.Write<uint32_t>(3);
		wire.Write(user);
		GameMessages::ChoiceBuildSelectionConfirmed read;
		ASSERT_TRUE(read.Deserialize(wire));
		EXPECT_EQ(read.index, 3u);
		EXPECT_EQ(read.user, user);
		RakNet::BitStream reserialized;
		read.Serialize(reserialized);
		EXPECT_PACKET_EQ(FromBitStream(wire), FromBitStream(reserialized));
	}

	RakNet::BitStream truncated;
	truncated.Write<uint32_t>(1);
	GameMessages::ChoiceBuildSelectionConfirmed msg;
	EXPECT_FALSE(msg.Deserialize(truncated));
}

// SetShootingGalleryReticuleEffect: the cooldown type, then the in-range type, each a u32 count and wide characters
TEST_F(ActivityMessagesTests, SetShootingGalleryReticuleEffectWireAndRoundTrip) {
	GameMessages::SetShootingGalleryReticuleEffect msg;
	msg.cooldownType = u"sgCoolDownSmall";
	msg.inRangeType = u"inRange3";
	RakNet::BitStream written;
	msg.Serialize(written);
	RakNet::BitStream expected;
	expected.Write<uint32_t>(15);
	for (const char16_t c : std::u16string(u"sgCoolDownSmall")) expected.Write<uint16_t>(c);
	expected.Write<uint32_t>(8);
	for (const char16_t c : std::u16string(u"inRange3")) expected.Write<uint16_t>(c);
	ASSERT_EQ(written.GetNumberOfBitsUsed(), expected.GetNumberOfBitsUsed());
	EXPECT_EQ(std::memcmp(written.GetData(), expected.GetData(), expected.GetNumberOfBytesUsed()), 0);

	GameMessages::SetShootingGalleryReticuleEffect read;
	ASSERT_TRUE(read.Deserialize(written));
	EXPECT_EQ(read.cooldownType, msg.cooldownType);
	EXPECT_EQ(read.inRangeType, msg.inRangeType);
}

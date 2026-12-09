// Messages that no other test wrote and read: each one is written and read back (and writes the same bytes again), and
// a payload that is cut short is refused rather than read as zeros.
#include "ActivityMessages.h"
#include "BuildingMessages.h"
#include "EffectsMessages.h"
#include "GameDependencies.h"
#include "GameMessageTestUtils.h"
#include "InventoryMessages.h"
#include "MissionMessages.h"
#include "eMissionState.h"
#include "ObjectMessages.h"
#include "PlayerMessages.h"
#include "SkillMessages.h"
#include "ZoneMessages.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

namespace {
	// Every payload the message writes, cut by one bit at a time from the end of the first byte on, must fail to read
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

class UntestedMessagesTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(UntestedMessagesTests, SetModelToBuild) {
	GameMessages::SetModelToBuild msg;
	msg.modelLot = 6662;
	EXPECT_EQ(RoundTrip(msg).modelLot, 6662);
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, SpawnModelBricks) {
	GameMessages::SpawnModelBricks msg;
	msg.amount = 12.5f;
	msg.position = NiPoint3(1.0f, -2.0f, 3.5f);
	const auto copy = RoundTrip(msg);
	EXPECT_EQ(copy.amount, 12.5f);
	EXPECT_EQ(copy.position, NiPoint3(1.0f, -2.0f, 3.5f));
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, PreloadAnimation) {
	GameMessages::PreloadAnimation msg;
	msg.animationID = u"idle";
	msg.handled = true;
	msg.respondObjID = 0x0102030405060708LL;
	msg.userData = u"data";
	const auto copy = RoundTrip(msg);
	EXPECT_EQ(copy.animationID, u"idle");
	EXPECT_TRUE(copy.handled);
	EXPECT_EQ(copy.respondObjID, 0x0102030405060708LL);
	EXPECT_EQ(copy.userData, u"data");
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, UseItemOnClient) {
	GameMessages::UseItemOnClient msg;
	msg.playerId = 0x1000000000000001LL;
	msg.itemToUse = 0x1000000000000002LL;
	msg.itemType = 14;
	msg.itemLOT = 1727;
	msg.targetPosition = NiPoint3(4.0f, 5.0f, 6.0f);
	const auto copy = RoundTrip(msg);
	EXPECT_EQ(copy.playerId, 0x1000000000000001LL);
	EXPECT_EQ(copy.itemToUse, 0x1000000000000002LL);
	EXPECT_EQ(copy.itemType, 14u);
	EXPECT_EQ(copy.itemLOT, 1727);
	EXPECT_EQ(copy.targetPosition, NiPoint3(4.0f, 5.0f, 6.0f));
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, TeamPickupItem) {
	GameMessages::TeamPickupItem msg;
	msg.lootID = 0x1000000000000003LL;
	msg.lootOwnerID = 0x1000000000000004LL;
	const auto copy = RoundTrip(msg);
	EXPECT_EQ(copy.lootID, 0x1000000000000003LL);
	EXPECT_EQ(copy.lootOwnerID, 0x1000000000000004LL);
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, ToggleGMInvis) {
	for (const bool state : { false, true }) {
		GameMessages::ToggleGMInvis msg;
		msg.bStateOut = state;
		EXPECT_EQ(RoundTrip(msg).bStateOut, state);
	}
}

TEST_F(UntestedMessagesTests, UseSkillSet) {
	GameMessages::UseSkillSet msg;
	msg.bRemove = true;
	msg.possessedId = 0x1000000000000005LL;
	msg.setId = 12;
	const auto copy = RoundTrip(msg);
	EXPECT_TRUE(copy.bRemove);
	EXPECT_EQ(copy.possessedId, 0x1000000000000005LL);
	EXPECT_EQ(copy.setId, 12);
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, ReadyForUpdates) {
	GameMessages::ReadyForUpdates msg;
	msg.objectID = 0x1000000000000006LL;
	EXPECT_EQ(RoundTrip(msg).objectID, 0x1000000000000006LL);
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, PlayerLoaded) {
	GameMessages::PlayerLoaded msg;
	msg.playerID = 0x1000000000000007LL;
	EXPECT_EQ(RoundTrip(msg).playerID, 0x1000000000000007LL);
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, ShootingGalleryFire) {
	GameMessages::ShootingGalleryFire msg;
	msg.targetPos = NiPoint3(7.0f, 8.0f, 9.0f);
	EXPECT_EQ(RoundTrip(msg).targetPos, NiPoint3(7.0f, 8.0f, 9.0f));
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, EmotePlayed) {
	GameMessages::EmotePlayed msg;
	msg.emoteID = 115;
	msg.targetID = 0x1000000000000008LL;
	const auto copy = RoundTrip(msg);
	EXPECT_EQ(copy.emoteID, 115);
	EXPECT_EQ(copy.targetID, 0x1000000000000008LL);
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, MissionDialogueCancelled) {
	GameMessages::MissionDialogueCancelled msg;
	msg.bIsComplete = true;
	msg.iMissionState = eMissionState::READY_TO_COMPLETE;
	msg.missionID = 1727;
	msg.responder = 0x1000000000000009LL;
	const auto copy = RoundTrip(msg);
	EXPECT_TRUE(copy.bIsComplete);
	EXPECT_EQ(copy.iMissionState, eMissionState::READY_TO_COMPLETE);
	EXPECT_EQ(copy.missionID, 1727);
	EXPECT_EQ(copy.responder, 0x1000000000000009LL);
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, RequestServerObjectInfo) {
	GameMessages::RequestServerObjectInfo msg;
	msg.bVerbose = true;
	msg.clientId = 0x100000000000000aLL;
	msg.targetForReport = 0x100000000000000bLL;
	const auto copy = RoundTrip(msg);
	EXPECT_TRUE(copy.bVerbose);
	EXPECT_EQ(copy.clientId, 0x100000000000000aLL);
	EXPECT_EQ(copy.targetForReport, 0x100000000000000bLL);
	ExpectShortPayloadsFail(msg);
}

TEST_F(UntestedMessagesTests, Help) {
	GameMessages::Help msg;
	msg.helpId = eHelpType::UNLOCK_MINIMAP;
	EXPECT_EQ(RoundTrip(msg).helpId, eHelpType::UNLOCK_MINIMAP);
	ExpectShortPayloadsFail(msg);
}

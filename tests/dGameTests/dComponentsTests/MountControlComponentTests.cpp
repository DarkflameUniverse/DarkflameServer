// The mount element of a character's save: LWOMountControlComponent::LoadFromSaveData reads <mnt a>, and
// every live save had the element, always as <mnt a="0"/> (450 looked at).
#include "GameDependencies.h"

#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "MountControlComponent.h"
#include "MovementMessages.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include "tinyxml2.h"

#include <gtest/gtest.h>

using namespace PacketTestUtils;
#include <string>

class MountControlComponentTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }

	static std::string Print(const tinyxml2::XMLDocument& doc) {
		tinyxml2::XMLPrinter printer(nullptr, true);
		doc.Print(&printer);
		return printer.CStr();
	}
};

// A save from before the element was written gains it, and nothing else changes
TEST_F(MountControlComponentTests, OldSaveGainsTheElement) {
	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj v="1"><mf hc="1"/><char cc="5"/><dest hm="4"/></obj>)"), tinyxml2::XML_SUCCESS);
	Entity player(70, info);
	auto* const mountControl = player.AddComponent<MountControlComponent>(-1);
	mountControl->LoadFromSaveData(doc);
	EXPECT_EQ(mountControl->GetSavedMountItemID(), LWOOBJID_EMPTY);
	mountControl->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><mf hc="1"/><char cc="5"/><dest hm="4"/><mnt a="0"/></obj>)");
	// Saving again changes nothing
	mountControl->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><mf hc="1"/><char cc="5"/><dest hm="4"/><mnt a="0"/></obj>)");
}

// Live wrote 0 in every save, so 0 is written while a mount is ridden as well. A save that holds another value is
// read without failing and gets 0 at the next save.
TEST_F(MountControlComponentTests, ZeroIsWrittenAlsoWhileRiding) {
	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj v="1"><mis/><mnt a="1152921510436607007"/><dest hm="4"/></obj>)"), tinyxml2::XML_SUCCESS);
	Entity player(71, info);
	auto* const mountControl = player.AddComponent<MountControlComponent>(-1);
	mountControl->LoadFromSaveData(doc);
	EXPECT_EQ(mountControl->GetSavedMountItemID(), 1152921510436607007LL);
	// The saved item is not ridden
	EXPECT_EQ(mountControl->GetMountInventoryID(), LWOOBJID_EMPTY);

	mountControl->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><mis/><mnt a="0"/><dest hm="4"/></obj>)");

	mountControl->SetMountInventoryID(1152921510436607123LL);
	mountControl->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><mis/><mnt a="0"/><dest hm="4"/></obj>)");
}

// An a that is not a number is not an error: nothing is read and 0 is written
TEST_F(MountControlComponentTests, AnUnreadableValueDoesNotFail) {
	tinyxml2::XMLDocument doc;
	ASSERT_EQ(doc.Parse(R"(<obj v="1"><mnt a="x"/></obj>)"), tinyxml2::XML_SUCCESS);
	Entity player(72, info);
	auto* const mountControl = player.AddComponent<MountControlComponent>(-1);
	mountControl->LoadFromSaveData(doc);
	EXPECT_EQ(mountControl->GetSavedMountItemID(), LWOOBJID_EMPTY);
	mountControl->WriteSaveData(doc);
	EXPECT_EQ(Print(doc), R"(<obj v="1"><mnt a="0"/></obj>)");
}

// The mount item being ridden is the mount control's (the client's SetMountInventoryID / GetMountInventoryID): setting
// it with broadcast tells every client
TEST_F(MountControlComponentTests, TheRiddenMountItemIsBroadcast) {
	Entity player(73, info);
	auto* const mountControl = player.AddComponent<MountControlComponent>(-1);
	EXPECT_EQ(mountControl->GetMountInventoryID(), LWOOBJID_EMPTY);

	const auto quiet = Capture([&] { mountControl->SetMountInventoryID(0x1000000000000123LL); });
	EXPECT_TRUE(quiet.empty());
	EXPECT_EQ(mountControl->GetMountInventoryID(), 0x1000000000000123LL);

	const auto sent = Capture([&] { mountControl->SetMountInventoryID(0x1000000000000456LL, true); });
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_TRUE(sent[0].broadcast);
	GameMessages::SetMountInventoryID expected;
	expected.target = 73;
	expected.inventoryMountID = 0x1000000000000456LL;
	EXPECT_PACKET_EQ(FromCapture(sent[0]), GameMessageTestUtils::StructPacket(expected));
}

// MountFailureResponse goes to the rider only: the target, the message ID and the reason as a 32 bit integer
TEST_F(MountControlComponentTests, AFailureGoesToTheRider) {
	Character character(1, nullptr);
	Entity player(74, info);
	player.SetCharacter(&character);
	player.AddComponent<CharacterComponent>(-1, &character, GameMessageTestUtils::ClientAddress());
	auto* const mountControl = player.AddComponent<MountControlComponent>(-1);
	const auto sent = Capture([&] { mountControl->SendMountFailure(GameMessages::MountFailureResponse::ZONE_DISALLOWED); });
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_FALSE(sent[0].broadcast);
	EXPECT_EQ(sent[0].sysAddr, GameMessageTestUtils::ClientAddress());
	GameMessages::MountFailureResponse expected;
	expected.target = 74;
	expected.failureReason = 6;
	EXPECT_PACKET_EQ(FromCapture(sent[0]), GameMessageTestUtils::StructPacket(expected));
	player.SetCharacter(nullptr);
}

// The message's bytes: the reason, 32 bits, nothing else; each reason reads back; a cut payload fails
TEST_F(MountControlComponentTests, MountFailureResponseBytes) {
	for (const int32_t reason : { 0, 1, 2, 3, 4, 5, 6, -1, 0x12345678 }) {
		GameMessages::MountFailureResponse msg;
		msg.failureReason = reason;
		RakNet::BitStream bitStream;
		msg.Serialize(bitStream);
		ASSERT_EQ(bitStream.GetNumberOfBitsUsed(), 32u);
		int32_t written{};
		bitStream.Read(written);
		EXPECT_EQ(written, reason);
		EXPECT_EQ(GameMessageTestUtils::RoundTrip(msg).failureReason, reason);
	}
	GameMessages::MountFailureResponse cut;
	RakNet::BitStream shortStream;
	shortStream.Write<uint16_t>(6);
	EXPECT_FALSE(cut.Deserialize(shortStream));
}

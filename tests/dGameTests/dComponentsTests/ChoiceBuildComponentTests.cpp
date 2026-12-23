#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "CDChoiceBuildComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ChoiceBuildComponent.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "GameMessages.h"
#include "MessageType/Game.h"
#include "QuickBuildComponent.h"
#include "SimplePhysicsComponent.h"

#include <memory>
#include <vector>

namespace {
	std::vector<uint8_t> Bytes(const RakNet::BitStream& stream) {
		return { stream.GetData(), stream.GetData() + stream.GetNumberOfBytesUsed() };
	}
}

class ChoiceBuildQuickBuildTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

// A quickbuild a choice build spawned has no activator, and its construction carries the reset time after the flag
TEST_F(ChoiceBuildQuickBuildTest, PickCarriesItsResetTime) {
	auto pickInfo = info;
	pickInfo.settings.Insert<bool>(u"is_ChoiceBuild", true);
	auto entity = std::make_unique<Entity>(0x0000400000000010LL, pickInfo);
	auto* const quickBuild = entity->AddComponent<QuickBuildComponent>(-1);
	ASSERT_NE(quickBuild, nullptr);
	quickBuild->SetResetTime(60.0f);
	EXPECT_TRUE(quickBuild->IsChoiceBuild());
	EXPECT_EQ(quickBuild->GetActivator(), nullptr);

	RakNet::BitStream stream;
	quickBuild->Serialize(stream, true);

	RakNet::BitStream expected;
	// No destroyable: three empty bits, then the scripted activity block with nobody building
	expected.Write(false);
	expected.Write(false);
	expected.Write(false);
	expected.Write(true);
	expected.Write<uint32_t>(0);
	// The state block
	expected.Write(true);
	expected.Write(eQuickBuildState::OPEN);
	expected.Write(false); // reset effect
	expected.Write(false); // activator
	expected.Write(0.0f);
	expected.Write(0.0f);
	expected.Write(true); // is choice build
	expected.Write(60.0f); // reset time
	expected.Write(quickBuild->GetActivatorPosition());
	expected.Write(true); // reposition the player

	EXPECT_EQ(stream.GetNumberOfBitsUsed(), expected.GetNumberOfBitsUsed());
	EXPECT_EQ(Bytes(stream), Bytes(expected));
}

// The stock rows write the selections with and without spaces after the commas
TEST(ChoiceBuildSelectionsTest, ParsesTheStockRows) {
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("5846,5847,5848,5845"), (std::vector<LOT>{ 5846, 5847, 5848, 5845 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("6412, 6413, 8568"), (std::vector<LOT>{ 6412, 6413, 8568 }));
}

TEST(ChoiceBuildSelectionsTest, SkipsWhatDoesNotParse) {
	EXPECT_TRUE(CDChoiceBuildComponentTable::ParseSelections("").empty());
	EXPECT_TRUE(CDChoiceBuildComponentTable::ParseSelections(" , ,").empty());
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("7003,,x,7004"), (std::vector<LOT>{ 7003, 7004 }));
	EXPECT_EQ(CDChoiceBuildComponentTable::ParseSelections("\t7003 ,7004\t"), (std::vector<LOT>{ 7003, 7004 }));
}

// A flag, then the state (u32), the pick (u64) and the user (u64): always in a construction, in an update only
// after a change
TEST_F(ChoiceBuildQuickBuildTest, ChoiceBuildSerialization) {
	auto entity = std::make_unique<Entity>(0x0000400000000020LL, info);
	auto* const choiceBuild = entity->AddComponent<ChoiceBuildComponent>(4);
	ASSERT_NE(choiceBuild, nullptr);

	RakNet::BitStream waiting;
	waiting.Write(true);
	waiting.Write<uint32_t>(0);
	waiting.Write<LWOOBJID>(LWOOBJID_EMPTY);
	waiting.Write<LWOOBJID>(LWOOBJID_EMPTY);

	RakNet::BitStream construction;
	choiceBuild->Serialize(construction, true);
	EXPECT_EQ(construction.GetNumberOfBitsUsed(), 161u);
	EXPECT_EQ(Bytes(construction), Bytes(waiting));

	RakNet::BitStream unchanged;
	choiceBuild->Serialize(unchanged, false);
	EXPECT_EQ(unchanged.GetNumberOfBitsUsed(), 1u);
	EXPECT_EQ(Bytes(unchanged), (std::vector<uint8_t>{ 0x00 }));

	choiceBuild->SetState(ChoiceBuildComponent::eState::BUILDING, 0x0000400000000002LL, 0x1000000000000001LL);
	RakNet::BitStream building;
	building.Write(true);
	building.Write<uint32_t>(1);
	building.Write<LWOOBJID>(0x0000400000000002LL);
	building.Write<LWOOBJID>(0x1000000000000001LL);

	RakNet::BitStream update;
	choiceBuild->Serialize(update, false);
	EXPECT_EQ(update.GetNumberOfBitsUsed(), 161u);
	EXPECT_EQ(Bytes(update), Bytes(building));

	// Sent once, but a later construction still has the current state
	RakNet::BitStream afterUpdate;
	choiceBuild->Serialize(afterUpdate, false);
	EXPECT_EQ(afterUpdate.GetNumberOfBitsUsed(), 1u);
	RakNet::BitStream laterConstruction;
	choiceBuild->Serialize(laterConstruction, true);
	EXPECT_EQ(Bytes(laterConstruction), Bytes(building));
}

// Using a choice build, cancelling, and what a pick from the wrong player or out of range does
class ChoiceBuildFlowTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();

		auto& rows = CDClientManager::GetEntriesMutable<CDChoiceBuildComponentTable>();
		rows.clear();
		rows.push_back(CDChoiceBuildComponent{ .id = 4, .selections = { 7003, 7004, 7005 }, .imaginationOverride = 2 });

		auto playerInfo = info;
		playerInfo.lot = 1;
		player = std::make_unique<Entity>(0x1000000000000001LL, playerInfo);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		SystemAddress address{};
		address.binaryAddress = 0x0100007F;
		address.port = 1001;
		player->AddComponent<CharacterComponent>(-1, character.get(), address);
		destroyable = player->AddComponent<DestroyableComponent>(-1);
		destroyable->SetMaxImagination(10.0f);
		destroyable->SetImagination(10);

		choiceBuildEntity = std::make_unique<Entity>(0x0000400000000100LL, info);
		physics = choiceBuildEntity->AddComponent<SimplePhysicsComponent>(1);
		physics->SetPosition(NiPoint3(5.0f, 0.0f, 0.0f));
		choiceBuild = choiceBuildEntity->AddComponent<ChoiceBuildComponent>(4);
	}

	void TearDown() override {
		choiceBuild = nullptr;
		choiceBuildEntity.reset();
		player->SetCharacter(nullptr);
		player.reset();
		character.reset();
		TearDownDependencies();
	}

	// The game message id of the last packet sent, or 0 if none was sent
	uint16_t LastSentMessageID() {
		auto* const sent = static_cast<dServerMock*>(Game::server)->GetMostRecentBitStream();
		if (!sent) return 0;
		sent->ResetReadPointer();
		uint8_t packetID{};
		uint16_t serviceType{};
		uint32_t messageType{};
		uint8_t padding{};
		LWOOBJID target{};
		uint16_t messageID{};
		sent->Read(packetID);
		sent->Read(serviceType);
		sent->Read(messageType);
		sent->Read(padding);
		sent->Read(target);
		sent->Read(messageID);
		return messageID;
	}

	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	DestroyableComponent* destroyable{};
	std::unique_ptr<Entity> choiceBuildEntity;
	SimplePhysicsComponent* physics{};
	ChoiceBuildComponent* choiceBuild{};
};

TEST_F(ChoiceBuildFlowTest, ReadsItsRowAndTheLevelOverride) {
	EXPECT_EQ(choiceBuild->GetSelections(), (std::vector<LOT>{ 7003, 7004, 7005 }));
	EXPECT_EQ(choiceBuild->GetImaginationOverride(), 2);

	auto overrideInfo = info;
	overrideInfo.settings.Insert<int32_t>(u"imaginationoverride", -1);
	Entity overridden(0x0000400000000101LL, overrideInfo);
	EXPECT_EQ(overridden.AddComponent<ChoiceBuildComponent>(4)->GetImaginationOverride(), -1);
}

// Using it makes the player the user and opens their window
TEST_F(ChoiceBuildFlowTest, UseOpensTheWindow) {
	choiceBuild->OnUse(player.get());
	EXPECT_EQ(choiceBuild->GetUserID(), player->GetObjectID());
	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::WAITING);
	EXPECT_EQ(LastSentMessageID(), static_cast<uint16_t>(MessageType::Game::ENABLE_ACTIVITY));
}

TEST_F(ChoiceBuildFlowTest, UseNeedsAPlayer) {
	Entity notAPlayer(0x0000400000000102LL, info);
	choiceBuild->OnUse(&notAPlayer);
	choiceBuild->OnUse(nullptr);
	EXPECT_EQ(choiceBuild->GetUserID(), LWOOBJID_EMPTY);
}

TEST_F(ChoiceBuildFlowTest, UseNeedsTheOverridesImagination) {
	destroyable->SetImagination(1);
	choiceBuild->OnUse(player.get());
	EXPECT_EQ(choiceBuild->GetUserID(), LWOOBJID_EMPTY);

	destroyable->SetImagination(2);
	choiceBuild->OnUse(player.get());
	EXPECT_EQ(choiceBuild->GetUserID(), player->GetObjectID());
}

TEST_F(ChoiceBuildFlowTest, UseNeedsToBeInRange) {
	physics->SetPosition(NiPoint3(ChoiceBuildComponent::INTERACTION_DISTANCE + 0.1f, 0.0f, 0.0f));
	choiceBuild->OnUse(player.get());
	EXPECT_EQ(choiceBuild->GetUserID(), LWOOBJID_EMPTY);

	physics->SetPosition(NiPoint3(ChoiceBuildComponent::INTERACTION_DISTANCE, 0.0f, 0.0f));
	choiceBuild->OnUse(player.get());
	EXPECT_EQ(choiceBuild->GetUserID(), player->GetObjectID());
}

// Closing the window lets the user go, but only the user can close it
TEST_F(ChoiceBuildFlowTest, OnlyTheUserCancels) {
	choiceBuild->OnUse(player.get());
	Entity someoneElse(0x1000000000000002LL, info);
	choiceBuild->OnActivityExit(someoneElse);
	EXPECT_EQ(choiceBuild->GetUserID(), player->GetObjectID());

	choiceBuild->OnActivityExit(*player);
	EXPECT_EQ(choiceBuild->GetUserID(), LWOOBJID_EMPTY);
	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::WAITING);
}

// Closing the window tells clients the choice build is building for one update, so they remove the user's preview, then
// sends the real state
TEST_F(ChoiceBuildFlowTest, ExitClearsThePreview) {
	choiceBuild->OnUse(player.get());
	RakNet::BitStream opened;
	choiceBuild->Serialize(opened, false);

	choiceBuild->OnActivityExit(*player);
	RakNet::BitStream expected;
	expected.Write(true);
	expected.Write<uint32_t>(1);
	expected.Write<LWOOBJID>(LWOOBJID_EMPTY);
	expected.Write<LWOOBJID>(LWOOBJID_EMPTY);

	// A construction gets the real state
	RakNet::BitStream waiting;
	waiting.Write(true);
	waiting.Write<uint32_t>(0);
	waiting.Write<LWOOBJID>(LWOOBJID_EMPTY);
	waiting.Write<LWOOBJID>(LWOOBJID_EMPTY);
	RakNet::BitStream construction;
	choiceBuild->Serialize(construction, true);
	EXPECT_EQ(Bytes(construction), Bytes(waiting));

	RakNet::BitStream clearing;
	choiceBuild->Serialize(clearing, false);
	EXPECT_EQ(Bytes(clearing), Bytes(expected));
	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::WAITING);

	choiceBuild->Update(0.0f);
	RakNet::BitStream real;
	choiceBuild->Serialize(real, false);
	EXPECT_EQ(Bytes(real), Bytes(waiting));

	choiceBuild->Update(0.0f);
	RakNet::BitStream after;
	choiceBuild->Serialize(after, false);
	EXPECT_EQ(after.GetNumberOfBitsUsed(), 1u);

	// The choice build can be used again at once
	choiceBuild->OnUse(player.get());
	EXPECT_EQ(choiceBuild->GetUserID(), player->GetObjectID());
}

// A pick from someone who isn't choosing or out of range of the selections does nothing, and one from too far away
// spawns nothing
TEST_F(ChoiceBuildFlowTest, BadPicksDoNothing) {
	choiceBuild->OnSelectionConfirmed(*player, 0); // nobody used it
	EXPECT_EQ(choiceBuild->GetChildObject(), LWOOBJID_EMPTY);

	choiceBuild->OnUse(player.get());
	choiceBuild->OnSelectionConfirmed(*player, 3);
	choiceBuild->OnSelectionConfirmed(*player, UINT32_MAX);
	Entity someoneElse(0x1000000000000002LL, info);
	choiceBuild->OnSelectionConfirmed(someoneElse, 0);

	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::WAITING);
	EXPECT_EQ(choiceBuild->GetChildObject(), LWOOBJID_EMPTY);
	EXPECT_EQ(choiceBuild->GetUserID(), player->GetObjectID());

	// A pick the user can no longer make lets them go
	physics->SetPosition(NiPoint3(ChoiceBuildComponent::INTERACTION_DISTANCE + 1.0f, 0.0f, 0.0f));
	choiceBuild->OnSelectionConfirmed(*player, 0);

	EXPECT_EQ(choiceBuild->GetState(), ChoiceBuildComponent::eState::WAITING);
	EXPECT_EQ(choiceBuild->GetChildObject(), LWOOBJID_EMPTY);
	EXPECT_EQ(choiceBuild->GetUserID(), LWOOBJID_EMPTY);
}

TEST_F(ChoiceBuildFlowTest, PickWithoutTheImaginationLetsTheUserGo) {
	choiceBuild->OnUse(player.get());
	destroyable->SetImagination(1);
	choiceBuild->OnSelectionConfirmed(*player, 0);

	EXPECT_EQ(choiceBuild->GetChildObject(), LWOOBJID_EMPTY);
	EXPECT_EQ(choiceBuild->GetUserID(), LWOOBJID_EMPTY);
}

// A pick that can't deserialize is dropped before it is handled
TEST(ChoiceBuildSelectionConfirmedTest, TruncatedPickFailsToRead) {
	RakNet::BitStream full;
	full.Write<uint32_t>(2);
	full.Write<LWOOBJID>(0x1000000000000001LL);
	GameMessages::ChoiceBuildSelectionConfirmed read{};
	ASSERT_TRUE(read.Deserialize(full));
	EXPECT_EQ(read.index, 2u);
	EXPECT_EQ(read.user, 0x1000000000000001LL);

	RakNet::BitStream truncated;
	truncated.Write<uint32_t>(1);
	GameMessages::ChoiceBuildSelectionConfirmed msg{};
	EXPECT_FALSE(msg.Deserialize(truncated));
}

// bEnable then bFail, one bit each
TEST(ChoiceBuildEnableActivityTest, Bits) {
	GameMessages::EnableActivity enable{};
	enable.bEnable = true;
	RakNet::BitStream stream;
	enable.Serialize(stream);
	EXPECT_EQ(stream.GetNumberOfBitsUsed(), 2u);
	EXPECT_EQ(Bytes(stream), (std::vector<uint8_t>{ 0x80 }));
}

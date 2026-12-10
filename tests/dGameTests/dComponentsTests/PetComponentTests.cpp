#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "PetComponent.h"
#include "Entity.h"
#include "eReplicaComponentType.h"
#include "ePetAbilityType.h"
#include "eStateChangeType.h"
#include "EffectsMessages.h"
#include "SimplePhysicsComponent.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

class PetTest : public GameDependenciesTest {
protected:
	Entity* baseEntity;
	PetComponent* petComponent;
	RakNet::BitStream bitStream;

	void SetUp() override {
		SetUpDependencies();

		// Set up entity and pet component
		baseEntity = new Entity(15, GameDependenciesTest::info);
		petComponent = baseEntity->AddComponent<PetComponent>(1);

		// Initialize some values to be not default

	}

	void TearDown() override {
		delete baseEntity;
		TearDownDependencies();
	}
};

TEST_F(PetTest, PlacementNewAddComponentTest) {
	// Test adding component
	ASSERT_NE(petComponent, nullptr);
	baseEntity->AddComponent<PetComponent>(1);
	ASSERT_NE(baseEntity->GetComponent<PetComponent>(), nullptr);

	// Test getting initial status
	ASSERT_EQ(petComponent->GetParent()->GetObjectID(), 15);
	ASSERT_EQ(petComponent->GetAbility(), ePetAbilityType::Invalid);
}

// The client reads the names bit on every update while the pet is dirty (as live wrote it); DLU wrote it only on
// construction, so the client took the next component's first bit for it
TEST_F(PetTest, UpdateWritesTheNamesBit) {
	petComponent->SetStatus(2); // the block is written only when it changed
	petComponent->Serialize(bitStream, false);
	// dirty, status, ability, interaction, owner, names
	EXPECT_EQ(bitStream.GetNumberOfBitsUsed(), 1u + 32 + 32 + 1 + 1 + 1);
	bitStream.IgnoreBits(1 + 32 + 32 + 1 + 1);
	bool names = true;
	ASSERT_TRUE(bitStream.Read(names));
	EXPECT_FALSE(names);
}

namespace {
	bool DeliverEmote(Entity& target, Entity& sender, const int32_t emoteID) {
		GameMessages::PlayEmote emote;
		emote.target = target.GetObjectID();
		emote.emoteID = emoteID;
		GameMessages::NetGameMsgEvent<GameMessages::PlayEmote> event(emote);
		event.sysAddr = GameMessageTestUtils::ClientAddress();
		event.sender = &sender;
		return target.HandleMsg(event);
	}
}

// Live: after a failed taming build the tamer's client sends PlayEmote (205, disapprove) to the wild pet itself, and
// the server shows it to everyone as played by the pet (2014 captures, Pet Cove cat and bunny)
TEST_F(PetTest, ClientEmoteForANearbyWildPetIsPlayedByThePet) {
	baseEntity->AddComponent<SimplePhysicsComponent>(-1)->SetPosition({ 10.0f, 0.0f, 0.0f });
	Entity player(0x1000000000000001LL, GameDependenciesTest::info);
	auto* const playerPhysics = player.AddComponent<SimplePhysicsComponent>(-1);
	playerPhysics->SetPosition({ 12.0f, 0.0f, 0.0f });

	auto sent = GameMessageTestUtils::Capture([&] { EXPECT_TRUE(DeliverEmote(*baseEntity, player, 205)); });
	const auto played = GameMessageTestUtils::SentGameMessages<GameMessages::EmotePlayed>(sent);
	ASSERT_EQ(played.size(), 1u);
	EXPECT_EQ(played[0].target, 15);
	EXPECT_EQ(played[0].emoteID, 205);
	EXPECT_TRUE(sent[0].broadcast);

	// A player far from a pet it is not taming cannot have it emote
	playerPhysics->SetPosition({ 10.0f + PetComponent::EMOTE_RANGE + 1.0f, 0.0f, 0.0f });
	sent = GameMessageTestUtils::Capture([&] { EXPECT_FALSE(DeliverEmote(*baseEntity, player, 205)); });
	EXPECT_TRUE(sent.empty());
}

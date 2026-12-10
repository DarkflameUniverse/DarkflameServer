#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "Entity.h"
#include "EntityManager.h"
#include "MovementMessages.h"
#include "PossessorComponent.h"
#include "PossessableComponent.h"
#include "ReplicaLiveBits.h"
#include "ZoneMessages.h"
#include "CDClientDatabase.h"
#include "ReceivedMsg.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

// The two messages a player's client sends about a possession (a car, a mount): they are for the player that sent them
class PossessionReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID MOUNT = 0x1000000000000040LL;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> mount;
	PossessorComponent* possessor{};

	void SetUp() override {
		SetUpDependencies();
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		possessor = player->AddComponent<PossessorComponent>(-1);
		other = std::make_unique<Entity>(PLAYER + 1, info);
		other->AddComponent<PossessorComponent>(-1);
		info.lot = 0;
		mount = std::make_unique<Entity>(MOUNT, info);
		Game::entityManager->_addEntity(player.get());
		Game::entityManager->_addEntity(other.get());
		Game::entityManager->_addEntity(mount.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(MOUNT);
		Game::entityManager->_removeEntity(PLAYER + 1);
		Game::entityManager->_removeEntity(PLAYER);
		mount.reset();
		other.reset();
		player.reset();
		TearDownDependencies();
	}

	template<typename Msg>
	bool Deliver(Entity& to, Msg msg, Entity* const sender) {
		msg.target = to.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return to.HandleMsg(event);
	}

	void Mount() {
		possessor->SetPossessable(MOUNT);
		possessor->SetIsDismounting(true);
	}
};

TEST_F(PossessionReceivedTests, DismountCompleteFinishesTheDismountOfTheSender) {
	GameMessages::DismountComplete msg;
	msg.mountID = MOUNT;
	Mount();

	// Another player's client, or an address with no player, finishes nothing
	EXPECT_FALSE(Deliver(*player, msg, other.get()));
	EXPECT_FALSE(Deliver(*player, msg, nullptr));
	EXPECT_EQ(possessor->GetPossessable(), MOUNT);
	EXPECT_TRUE(possessor->GetIsDismounting());

	EXPECT_TRUE(Deliver(*player, msg, player.get()));
	EXPECT_EQ(possessor->GetPossessable(), LWOOBJID_EMPTY);
	EXPECT_FALSE(possessor->GetIsDismounting());
}

TEST_F(PossessionReceivedTests, DismountCompleteWithNothingMountedChangesNothing) {
	GameMessages::DismountComplete msg;
	Mount();
	EXPECT_TRUE(Deliver(*player, msg, player.get()));
	EXPECT_EQ(possessor->GetPossessable(), MOUNT);
}

TEST_F(PossessionReceivedTests, AcknowledgePossessionIsForTheSender) {
	GameMessages::AcknowledgePossession msg;
	msg.possessedObjID = MOUNT;
	EXPECT_FALSE(Deliver(*player, msg, other.get()));
	EXPECT_FALSE(Deliver(*player, msg, nullptr));
	EXPECT_TRUE(Deliver(*player, msg, player.get()));
	msg.possessedObjID = LWOOBJID_EMPTY;
	EXPECT_TRUE(Deliver(*player, msg, player.get()));
}

// Sent by the server itself (no client): the message is acted on without a sender
TEST_F(PossessionReceivedTests, ServerInternalSendsAreNotChecked) {
	GameMessages::DismountComplete msg;
	msg.mountID = MOUNT;
	Mount();
	msg.target = PLAYER;
	GameMessages::NetGameMsgEvent<GameMessages::DismountComplete> event(msg);
	EXPECT_TRUE(player->HandleMsg(event));
	EXPECT_EQ(possessor->GetPossessable(), LWOOBJID_EMPTY);
}

// A race car is constructed without its driver; the racer gets in once their client said it has loaded the car (live
// Velocity Lane race: the car's construction had no possessor, its next update had it, then the racer's update)
TEST_F(PossessionReceivedTests, APossessableWaitingForTheClientIsPossessedOnceItIsLoaded) {
	if (!CDClientDatabase::isConnected) CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
	auto* const possessable = mount->AddComponent<PossessableComponent>(-1);
	ReplicaLiveBits::Serialized(*possessable, true);
	possessor->PossessWhenReady(MOUNT, ePossessionType::ATTACHED_VISIBLE);
	EXPECT_EQ(possessable->GetPossessor(), LWOOBJID_EMPTY);
	EXPECT_EQ(possessor->GetPossessable(), LWOOBJID_EMPTY);

	GameMessages::ReadyForUpdates ready;
	// Another object loading, or another player's client, changes nothing
	ready.objectID = PLAYER + 1;
	EXPECT_TRUE(Deliver(*player, ready, player.get()));
	ready.objectID = MOUNT;
	EXPECT_FALSE(Deliver(*player, ready, other.get()));
	EXPECT_EQ(possessable->GetPossessor(), LWOOBJID_EMPTY);
	EXPECT_EQ(possessor->GetPossessable(), LWOOBJID_EMPTY);

	EXPECT_TRUE(Deliver(*player, ready, player.get()));
	EXPECT_EQ(possessable->GetPossessor(), PLAYER);
	EXPECT_EQ(possessor->GetPossessable(), MOUNT);
	EXPECT_EQ(possessor->GetPossessableType(), ePossessionType::ATTACHED_VISIBLE);
	// The possessable's update has its possessor (the live bits, for this player): dirty, possessor, no animation
	// flag, not depossessing immediately
	RakNet::BitStream expected;
	expected.Write1();
	expected.Write1();
	expected.Write(PLAYER);
	expected.Write0();
	expected.Write0();
	EXPECT_EQ(ReplicaLiveBits::Serialized(*possessable), ReplicaLiveBits::Of(expected));

	// Once only: the client loading the car again does not put the player back in
	possessable->SetPossessor(LWOOBJID_EMPTY);
	EXPECT_TRUE(Deliver(*player, ready, player.get()));
	EXPECT_EQ(possessable->GetPossessor(), LWOOBJID_EMPTY);
}

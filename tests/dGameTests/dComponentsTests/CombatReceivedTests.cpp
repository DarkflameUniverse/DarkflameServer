#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CombatMessages.h"
#include "ControllablePhysicsComponent.h"
#include "CppScripts.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "PossessableComponent.h"
#include "ReceivedMsg.h"
#include "ScriptComponent.h"
#include "ScriptedActivityComponent.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// Counts the players it is told resurrected
	class ResurrectProbe final : public CppScripts::Script {
	public:
		std::vector<LWOOBJID> resurrected;
		void OnPlayerResurrected(Entity* self, Entity* player) override { resurrected.push_back(player->GetObjectID()); }
	};
}

// The death and resurrection messages a client sends are handled by the DestroyableComponent of the object they are
// for, and only for the player that sent them.
class CombatReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID VEHICLE = 0x1000000000000010LL;
	static constexpr LWOOBJID NPC = 0x1000000000000020LL;
	static constexpr LWOOBJID ACTIVITY = 0x1000000000000030LL;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> other; // another player, whose messages must not act on the first
	std::unique_ptr<Entity> vehicle;
	std::unique_ptr<Entity> npc;
	std::unique_ptr<Entity> activity;
	std::unique_ptr<Character> character;
	std::unique_ptr<Character> otherCharacter;
	DestroyableComponent* destroyable{};
	DestroyableComponent* npcDestroyable{};
	ControllablePhysicsComponent* physics{};
	ResurrectProbe probe;

	static SystemAddress OtherAddress() {
		auto address = ClientAddress();
		address.port = 2004;
		return address;
	}

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();

		info.lot = 1; // a player
		registry.insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress())->InitializeStatisticsFromString("");
		destroyable = player->AddComponent<DestroyableComponent>(-1);
		destroyable->SetMaxHealth(10.0f);
		destroyable->SetHealth(10);
		physics = player->AddComponent<ControllablePhysicsComponent>(-1);
		other = std::make_unique<Entity>(PLAYER + 1, info);
		otherCharacter = std::make_unique<Character>(2, nullptr);
		other->SetCharacter(otherCharacter.get());
		other->AddComponent<CharacterComponent>(-1, otherCharacter.get(), OtherAddress())->InitializeStatisticsFromString("");

		info.lot = 999;
		vehicle = std::make_unique<Entity>(VEHICLE, info);
		vehicle->AddComponent<PossessableComponent>(-1)->SetPossessor(PLAYER);
		vehicle->AddComponent<DestroyableComponent>(-1)->SetHealth(10);
		npc = std::make_unique<Entity>(NPC, info);
		npcDestroyable = npc->AddComponent<DestroyableComponent>(-1);
		npcDestroyable->SetHealth(10);
		activity = std::make_unique<Entity>(ACTIVITY, info);
		activity->AddComponent<ScriptComponent>(-1)->SetScript(&probe);
		activity->AddComponent<ScriptedActivityComponent>(-1);
		for (auto* const entity : { player.get(), other.get(), vehicle.get(), npc.get(), activity.get() }) Game::entityManager->_addEntity(entity);
	}

	void TearDown() override {
		for (const auto id : { PLAYER, PLAYER + 1, VEHICLE, NPC, ACTIVITY }) Game::entityManager->_removeEntity(id);
		player->SetCharacter(nullptr);
		other->SetCharacter(nullptr);
		activity.reset();
		npc.reset();
		vehicle.reset();
		other.reset();
		player.reset();
		character.reset();
		otherCharacter.reset();
		TearDownDependencies();
	}

	// Delivers a message to target as a client at `address` playing `sender`, the way Received does
	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity* const sender, const SystemAddress& address = ClientAddress()) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = address;
		event.sender = sender;
		return target.HandleMsg(event);
	}
};

TEST_F(CombatReceivedTests, RequestDieSmashesThePlayerThatAskedForIt) {
	EXPECT_TRUE(Deliver(GameMessages::RequestDie{}, *player, player.get()));
	EXPECT_TRUE(destroyable->GetIsDead());
}

TEST_F(CombatReceivedTests, RequestDieAlsoWorksForTheVehicleThePlayerDrives) {
	EXPECT_TRUE(Deliver(GameMessages::RequestDie{}, *vehicle, player.get()));
	EXPECT_TRUE(vehicle->GetComponent<DestroyableComponent>()->GetIsDead());
}

TEST_F(CombatReceivedTests, RequestDieFromAnotherPlayerOrForAnotherObjectDoesNothing) {
	EXPECT_FALSE(Deliver(GameMessages::RequestDie{}, *player, other.get(), OtherAddress()));
	EXPECT_FALSE(destroyable->GetIsDead());
	EXPECT_FALSE(Deliver(GameMessages::RequestDie{}, *npc, player.get())); // not theirs to kill
	EXPECT_FALSE(npcDestroyable->GetIsDead());
	EXPECT_FALSE(Deliver(GameMessages::RequestDie{}, *vehicle, other.get(), OtherAddress()));
	EXPECT_FALSE(vehicle->GetComponent<DestroyableComponent>()->GetIsDead());
}

// The dispatcher's Received<RequestDie> hands the request to the component (a send by the server needs no sender)
TEST_F(CombatReceivedTests, ReceivedRequestDieReachesTheComponent) {
	GameMessages::Received<GameMessages::RequestDie> request;
	request.target = NPC;
	request.Handle(*npc, UNASSIGNED_SYSTEM_ADDRESS);
	EXPECT_TRUE(npcDestroyable->GetIsDead());
}

TEST_F(CombatReceivedTests, RequestSmashPlayerSmashesOnlyTheSender) {
	player->SetPlayerReadyForUpdates();
	EXPECT_FALSE(Deliver(GameMessages::RequestSmashPlayer{}, *player, other.get(), OtherAddress()));
	EXPECT_FALSE(Deliver(GameMessages::RequestSmashPlayer{}, *npc, player.get()));
	EXPECT_FALSE(destroyable->GetIsDead());
	EXPECT_FALSE(npcDestroyable->GetIsDead());
	EXPECT_TRUE(Deliver(GameMessages::RequestSmashPlayer{}, *player, player.get()));
	EXPECT_TRUE(destroyable->GetIsDead());
}

// A request to resurrect only resurrects an object that is dead and not already resurrecting, for the sender's player
TEST_F(CombatReceivedTests, RequestResurrectOnlyForADeadPlayerThatSentIt) {
	EXPECT_TRUE(Deliver(GameMessages::RequestResurrect{}, *player, player.get()));
	EXPECT_FALSE(destroyable->GetIsResurrecting()); // alive

	destroyable->SetIsDead(true);
	EXPECT_FALSE(Deliver(GameMessages::RequestResurrect{}, *player, other.get(), OtherAddress()));
	EXPECT_FALSE(destroyable->GetIsResurrecting());

	npcDestroyable->SetIsDead(true);
	EXPECT_FALSE(Deliver(GameMessages::RequestResurrect{}, *npc, player.get())); // a dead enemy stays dead
	EXPECT_FALSE(npcDestroyable->GetIsResurrecting());

	EXPECT_TRUE(Deliver(GameMessages::RequestResurrect{}, *player, player.get()));
	EXPECT_TRUE(destroyable->GetIsResurrecting());
}

// The player's Resurrect tells the zone's scripted objects; one from another player or for another object does not
TEST_F(CombatReceivedTests, ResurrectTellsTheScriptedObjectsOnlyForTheSender) {
	EXPECT_FALSE(Deliver(GameMessages::Resurrect{}, *player, other.get(), OtherAddress()));
	EXPECT_FALSE(Deliver(GameMessages::Resurrect{}, *npc, player.get()));
	EXPECT_TRUE(probe.resurrected.empty());

	EXPECT_TRUE(Deliver(GameMessages::Resurrect{}, *player, player.get()));
	EXPECT_EQ(probe.resurrected, std::vector<LWOOBJID>{ PLAYER });
}

// The bubble buff starts and ends for the player that asked, and ending it is confirmed to that player
TEST_F(CombatReceivedTests, BubbleBuffIsForTheSenderOnly) {
	GameMessages::ActivateBubbleBuff activate;
	activate.wszType = u"skunk";
	EXPECT_FALSE(Deliver(activate, *player, other.get(), OtherAddress()));
	EXPECT_FALSE(physics->GetIsInBubble());
	EXPECT_TRUE(Deliver(activate, *player, player.get()));
	EXPECT_TRUE(physics->GetIsInBubble());

	auto sent = Capture([&] { EXPECT_FALSE(Deliver(GameMessages::DeactivateBubbleBuff{}, *player, other.get(), OtherAddress())); });
	EXPECT_TRUE(physics->GetIsInBubble());
	EXPECT_TRUE(SentGameMessages<GameMessages::DeactivateBubbleBuffFromServer>(sent).empty());

	sent = Capture([&] { EXPECT_TRUE(Deliver(GameMessages::DeactivateBubbleBuff{}, *player, player.get())); });
	EXPECT_FALSE(physics->GetIsInBubble());
	const auto confirmed = SentGameMessages<GameMessages::DeactivateBubbleBuffFromServer>(sent);
	ASSERT_EQ(confirmed.size(), 1u);
	EXPECT_EQ(confirmed[0].target, PLAYER);
}

#include "GameDependencies.h"

#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDRailActivatorComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "MovementMessages.h"
#include "CombatMessages.h"
#include "ObjectMessages.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "RailActivatorComponent.h"
#include "PlayerForcedMovementComponent.h"

#include <gtest/gtest.h>

// The rider flags come from the RailActivatorComponent row; a level key, when there, replaces the row's value.
class RailActivatorComponentTests : public GameDependenciesTest {
protected:
	static constexpr int32_t COMPONENT_ID = 9999;
	std::unique_ptr<Entity> entity;

	void SetUp() override {
		SetUpDependencies();
		CDRailActivatorComponent row{};
		row.id = COMPONENT_ID;
		row.damageImmune = true;
		row.noAggro = true;
		row.showNameBillboard = true;
		CDClientManager::GetEntriesMutable<CDRailActivatorComponentTable>().push_back(row);

		// The entity's own LOT has no components, so it doesn't look anything up in a database
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		entity = std::make_unique<Entity>(1, info);
	}

	void TearDown() override {
		entity.reset();
		CDClientManager::GetEntriesMutable<CDRailActivatorComponentTable>().clear();
		TearDownDependencies();
	}
};

TEST_F(RailActivatorComponentTests, WithoutLevelKeysTheRowIsUsed) {
	const auto* const rail = entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
	EXPECT_TRUE(rail->GetDamageImmune());
	EXPECT_TRUE(rail->GetNoAggro());
	EXPECT_TRUE(rail->GetShowNameBillboard());
}

TEST_F(RailActivatorComponentTests, LevelKeysReplaceTheRow) {
	entity->SetVar<bool>(u"rail_activator_damage_immune", false);
	entity->SetVar<bool>(u"rail_no_aggro", false);
	entity->SetVar<bool>(u"rail_show_name_billboard", false);
	const auto* const rail = entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
	EXPECT_FALSE(rail->GetDamageImmune());
	EXPECT_FALSE(rail->GetNoAggro());
	EXPECT_FALSE(rail->GetShowNameBillboard());
}

TEST_F(RailActivatorComponentTests, NoRowAndNoKeysIsNotImmune) {
	const auto* const rail = entity->AddComponent<RailActivatorComponent>(COMPONENT_ID + 1);
	EXPECT_FALSE(rail->GetDamageImmune());
	EXPECT_FALSE(rail->GetNoAggro());
}

// Live answered the client's RequestRailActivatorState (1479, no payload; 152 packets) with
// NotifyRailActivatorStateChange (1478) to that client: every one of the 413 live packets was bActive = true (80).
TEST_F(RailActivatorComponentTests, RequestRailActivatorStateIsAnswered) {
	using namespace GameMessageTestUtils;
	entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
	GameMessages::RequestRailActivatorState request;
	request.target = entity->GetObjectID();
	GameMessages::NetGameMsgEvent<GameMessages::RequestRailActivatorState> event(request);
	event.sysAddr = ClientAddress();
	const auto packets = Capture([&] { EXPECT_TRUE(entity->HandleMsg(event)); });
	ASSERT_EQ(packets.size(), 1u);
	EXPECT_EQ(packets[0].sysAddr, ClientAddress());
	EXPECT_FALSE(packets[0].broadcast);
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 00 c6 05 80", 145), FromCapture(packets[0]));
}

// Any client may ask, an object without a rail answers nothing, and the server's own send has no one to tell
TEST_F(RailActivatorComponentTests, TheStateIsToldOnlyToTheAskingClient) {
	using namespace GameMessageTestUtils;
	entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
	Entity plain(2, info);
	GameMessages::RequestRailActivatorState request;
	GameMessages::NetGameMsgEvent<GameMessages::RequestRailActivatorState> internal(request);
	EXPECT_TRUE(Capture([&] { EXPECT_FALSE(entity->HandleMsg(internal)); }).empty());
	GameMessages::NetGameMsgEvent<GameMessages::RequestRailActivatorState> asked(request);
	asked.sysAddr = ClientAddress();
	EXPECT_TRUE(Capture([&] { EXPECT_FALSE(plain.HandleMsg(asked)); }).empty());
	const auto packets = Capture([&] { EXPECT_TRUE(entity->HandleMsg(asked)); });
	ASSERT_EQ(packets.size(), 1u);
	EXPECT_EQ(packets[0].sysAddr, ClientAddress());
}

TEST_F(RailActivatorComponentTests, InactiveRailIsReportedInactive) {
	using namespace GameMessageTestUtils;
	entity->SetVar<bool>(u"rail_activator_active", false);
	const auto* const rail = entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
	EXPECT_FALSE(rail->GetActive());
	GameMessages::NotifyRailActivatorStateChange notify;
	notify.bActive = false;
	EXPECT_FALSE(RoundTrip(notify).bActive);
}

// A rail that is off is not ridden: LWORailActivatorComponent::msgCheckUseRequirements refuses the use, so a
// client never asks for it
TEST_F(RailActivatorComponentTests, ARailThatIsOffIsNotUsed) {
	entity->SetVar<bool>(u"rail_activator_active", false);
	auto* const rail = entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
	Entity user(77, info);
	GameMessages::RequestUse use;
	GameMessages::RequestUseEvent event(use, user);
	EXPECT_TRUE(rail->OnRequestUse(event));
	EXPECT_TRUE(rail->GetEntitiesOnRail().empty());
}

TEST_F(RailActivatorComponentTests, ARailThatIsOnIsUsed) {
	auto* const rail = entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
	Entity user(78, info);
	GameMessages::RequestUse use;
	GameMessages::RequestUseEvent event(use, user);
	EXPECT_TRUE(rail->OnRequestUse(event));
	EXPECT_EQ(rail->GetEntitiesOnRail(), std::vector<LWOOBJID>{ 78 });
}

// The rider is on the rail from the SetRailMovement until their client cancels the movement at the end (live,
// Ninjago: the rider serialized with player_on_rail set right after SetRailMovement, and unset after their
// CancelRailMovement)
TEST_F(RailActivatorComponentTests, TheRiderIsOnTheRailUntilTheMovementEnds) {
	auto* const rail = entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
	Entity user(79, info);
	auto* const forcedMovement = user.AddComponent<PlayerForcedMovementComponent>(-1);
	GameMessages::RequestUse use;
	GameMessages::RequestUseEvent event(use, user);
	ASSERT_TRUE(rail->OnRequestUse(event));
	EXPECT_FALSE(forcedMovement->GetPlayerOnRail());

	rail->OnRailMovementReady(&user);
	EXPECT_TRUE(forcedMovement->GetPlayerOnRail());
	EXPECT_TRUE(forcedMovement->GetShowBillboard());

	rail->OnCancelRailMovement(&user);
	EXPECT_FALSE(forcedMovement->GetPlayerOnRail());
}

// A cancel from a player who is not riding this rail leaves their flag alone
TEST_F(RailActivatorComponentTests, ACancelFromSomeoneNotOnTheRailChangesNothing) {
	auto* const rail = entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
	Entity user(80, info);
	auto* const forcedMovement = user.AddComponent<PlayerForcedMovementComponent>(-1);
	forcedMovement->SetPlayerOnRail(true);
	rail->OnCancelRailMovement(&user);
	EXPECT_TRUE(forcedMovement->GetPlayerOnRail());
}

// The rail messages a client sends are heard by the player's own forced movement component, and only from that player
class RailMessagesReceivedTests : public RailActivatorComponentTests {
protected:
	std::unique_ptr<Entity> rider;
	std::unique_ptr<Entity> other;
	RailActivatorComponent* rail{};
	PlayerForcedMovementComponent* riderMovement{};
	PlayerForcedMovementComponent* otherMovement{};

	void SetUp() override {
		RailActivatorComponentTests::SetUp();
		rail = entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
		rider = std::make_unique<Entity>(0x1000000000000001LL, info);
		riderMovement = rider->AddComponent<PlayerForcedMovementComponent>(-1);
		other = std::make_unique<Entity>(0x1000000000000002LL, info);
		otherMovement = other->AddComponent<PlayerForcedMovementComponent>(-1);
		for (auto* const e : { entity.get(), rider.get(), other.get() }) Game::entityManager->_addEntity(e);
	}

	void TearDown() override {
		for (const auto id : { entity->GetObjectID(), rider->GetObjectID(), other->GetObjectID() }) Game::entityManager->_removeEntity(id);
		rider.reset();
		other.reset();
		RailActivatorComponentTests::TearDown();
	}

	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity* const sender) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = GameMessageTestUtils::ClientAddress();
		event.sender = sender;
		return target.HandleMsg(event);
	}

	void Ride() {
		GameMessages::RequestUse use;
		GameMessages::RequestUseEvent event(use, *rider);
		ASSERT_TRUE(rail->OnRequestUse(event));
	}
};

TEST_F(RailMessagesReceivedTests, TheRidersClientStartsTheirRail) {
	Ride();
	// not their own player: another player's client, no player, another object
	EXPECT_FALSE(Deliver(GameMessages::ClientRailMovementReady{}, *rider, other.get()));
	EXPECT_FALSE(Deliver(GameMessages::ClientRailMovementReady{}, *rider, nullptr));
	EXPECT_FALSE(Deliver(GameMessages::ClientRailMovementReady{}, *entity, rider.get()));
	EXPECT_FALSE(riderMovement->GetPlayerOnRail());

	EXPECT_TRUE(Deliver(GameMessages::ClientRailMovementReady{}, *rider, rider.get()));
	EXPECT_TRUE(riderMovement->GetPlayerOnRail());
	EXPECT_FALSE(otherMovement->GetPlayerOnRail());
}

TEST_F(RailMessagesReceivedTests, TheRidersClientEndsTheirRail) {
	Ride();
	ASSERT_TRUE(Deliver(GameMessages::ClientRailMovementReady{}, *rider, rider.get()));
	otherMovement->SetPlayerOnRail(true);

	EXPECT_FALSE(Deliver(GameMessages::CancelRailMovement{}, *rider, other.get()));
	EXPECT_FALSE(Deliver(GameMessages::CancelRailMovement{}, *rider, nullptr));
	EXPECT_TRUE(riderMovement->GetPlayerOnRail());
	EXPECT_EQ(rail->GetEntitiesOnRail(), std::vector<LWOOBJID>{ rider->GetObjectID() });

	EXPECT_TRUE(Deliver(GameMessages::CancelRailMovement{}, *rider, rider.get()));
	EXPECT_FALSE(riderMovement->GetPlayerOnRail());
	EXPECT_TRUE(rail->GetEntitiesOnRail().empty());
	// the other player's flag was theirs alone
	EXPECT_TRUE(otherMovement->GetPlayerOnRail());
}

// A cancel with no ride (a respawn sends one too) is heard and changes no rider
TEST_F(RailMessagesReceivedTests, ACancelWithoutARideIsHeard) {
	EXPECT_TRUE(Deliver(GameMessages::CancelRailMovement{}, *rider, rider.get()));
	EXPECT_TRUE(rail->GetEntitiesOnRail().empty());
	EXPECT_FALSE(riderMovement->GetPlayerOnRail());
}

// A server-internal send (no client) is the player's own
TEST_F(RailMessagesReceivedTests, AServerSendCancelsTheRide) {
	Ride();
	ASSERT_TRUE(Deliver(GameMessages::ClientRailMovementReady{}, *rider, rider.get()));
	GameMessages::CancelRailMovement cancel;
	cancel.target = rider->GetObjectID();
	GameMessages::NetGameMsgEvent<GameMessages::CancelRailMovement> event(cancel);
	EXPECT_TRUE(rider->HandleMsg(event));
	EXPECT_FALSE(riderMovement->GetPlayerOnRail());
}

// Live: the rail stun came with StartRailMovement and went with each cancel, once, whatever rails the zone has; the
// client's ready had none
TEST_F(RailMessagesReceivedTests, TheRailStunIsPoppedOncePerCancel) {
	using namespace GameMessageTestUtils;
	info.lot = 7;
	Entity secondRail(0x0000400000000099LL, info);
	secondRail.AddComponent<RailActivatorComponent>(COMPONENT_ID);
	Game::entityManager->_addEntity(&secondRail);

	Ride();
	auto sent = Capture([&] { ASSERT_TRUE(Deliver(GameMessages::ClientRailMovementReady{}, *rider, rider.get())); });
	EXPECT_TRUE(SentGameMessages<GameMessages::SetStunned>(sent).empty());
	EXPECT_TRUE(SentGameMessages<GameMessages::SetStunImmunity>(sent).empty());

	for (int ride = 0; ride < 2; ride++) {
		// on the rail, then a routine cancel with no ride (a respawn)
		sent = Capture([&] { ASSERT_TRUE(Deliver(GameMessages::CancelRailMovement{}, *rider, rider.get())); });
		const auto stuns = SentGameMessages<GameMessages::SetStunned>(sent);
		const auto immunities = SentGameMessages<GameMessages::SetStunImmunity>(sent);
		ASSERT_EQ(stuns.size(), 1u);
		ASSERT_EQ(immunities.size(), 1u);
		EXPECT_EQ(stuns[0].target, rider->GetObjectID());
		EXPECT_EQ(stuns[0].StateChangeType, eStateChangeType::POP);
		EXPECT_EQ(immunities[0].StateChangeType, eStateChangeType::POP);
		EXPECT_EQ(immunities[0].Caster, rider->GetObjectID());
	}
	Game::entityManager->_removeEntity(secondRail.GetObjectID());
}

// The stun live sent: no attack, equip, interact, move, turn or item use (jumping left alone), ignoring immunity; and
// immunity to every stun, cast by the rider
TEST_F(RailMessagesReceivedTests, TheRailStunIsLives) {
	using namespace GameMessageTestUtils;
	const auto sent = Capture([&] { RailActivatorComponent::SetRailStun(*rider, eStateChangeType::PUSH); });
	const auto stuns = SentGameMessages<GameMessages::SetStunned>(sent);
	const auto immunities = SentGameMessages<GameMessages::SetStunImmunity>(sent);
	ASSERT_EQ(stuns.size(), 1u);
	ASSERT_EQ(immunities.size(), 1u);
	const auto& stun = stuns[0];
	EXPECT_EQ(stun.StateChangeType, eStateChangeType::PUSH);
	EXPECT_EQ(stun.Originator, LWOOBJID_EMPTY);
	EXPECT_TRUE(stun.bCantAttack && stun.bCantEquip && stun.bCantInteract && stun.bCantMove && stun.bCantTurn && stun.bCantUseItem);
	EXPECT_FALSE(stun.bCantJump);
	EXPECT_FALSE(stun.bDontTerminateInteract);
	EXPECT_TRUE(stun.bIgnoreImmunity);
	const auto& immunity = immunities[0];
	EXPECT_EQ(immunity.Caster, rider->GetObjectID());
	EXPECT_TRUE(immunity.bImmuneToStunAttack && immunity.bImmuneToStunEquip && immunity.bImmuneToStunInteract && immunity.bImmuneToStunJump
		&& immunity.bImmuneToStunMove && immunity.bImmuneToStunTurn && immunity.bImmuneToStunUseItem);
}

// GetRailInfo: the rail the activator starts players on, from its level config
TEST_F(RailActivatorComponentTests, GetRailInfoAnswersTheRail) {
	entity->SetVar<std::u16string>(u"rail_path", u"NJ_Rail_02");
	entity->SetVar<uint32_t>(u"rail_path_start", 3);
	entity->SetVar<bool>(u"rail_path_direction", false);
	auto* const rail = entity->AddComponent<RailActivatorComponent>(COMPONENT_ID);
	rail->LoadConfigData();
	GameMessages::GetRailInfo info;
	info.target = entity->GetObjectID();
	EXPECT_TRUE(entity->HandleMsg(info));
	EXPECT_EQ(info.pathName, u"NJ_Rail_02");
	EXPECT_EQ(info.pathStart, 3u);
	EXPECT_FALSE(info.pathGoForward);
}

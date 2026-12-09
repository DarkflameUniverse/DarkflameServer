#include "PlayerForcedMovementComponent.h"
#include "Entity.h"
#include "ObjectLoadState.h"
#include "EntityManager.h"
#include "Game.h"
#include "GameMessages.h"
#include "MovementMessages.h"
#include "RailActivatorComponent.h"

PlayerForcedMovementComponent::PlayerForcedMovementComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	m_Parent = parent;
	RegisterMsg(&PlayerForcedMovementComponent::MsgClientRailMovementReady);
	RegisterMsg(&PlayerForcedMovementComponent::MsgCancelRailMovement);
}

bool PlayerForcedMovementComponent::MsgClientRailMovementReady(GameMessages::NetGameMsgEvent<GameMessages::ClientRailMovementReady>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	// The rail that has this player on it starts the movement
	for (const auto* const possibleRail : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::RAIL_ACTIVATOR)) {
		const auto* const rail = possibleRail->GetComponent<RailActivatorComponent>();
		if (rail) rail->OnRailMovementReady(m_Parent);
	}
	return true;
}

bool PlayerForcedMovementComponent::MsgCancelRailMovement(GameMessages::NetGameMsgEvent<GameMessages::CancelRailMovement>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	// Live popped the rail stun once for every cancel, on a rail or not (death, respawn), never once per rail
	RailActivatorComponent::SetRailStun(*m_Parent, eStateChangeType::POP);
	// The rail that has this player on it ends the ride
	for (const auto* const possibleRail : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::RAIL_ACTIVATOR)) {
		auto* const rail = possibleRail->GetComponent<RailActivatorComponent>();
		if (rail) rail->OnCancelRailMovement(m_Parent);
	}
	return true;
}

PlayerForcedMovementComponent::~PlayerForcedMovementComponent() {}

void PlayerForcedMovementComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	outBitStream.Write(m_DirtyInfo || bIsInitialUpdate);
	if (m_DirtyInfo || bIsInitialUpdate) {
		outBitStream.Write(m_PlayerOnRail);
		outBitStream.Write(m_ShowBillboard);
	}
	if (!bIsInitialUpdate) m_DirtyInfo = false;
}

void PlayerForcedMovementComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	// From the registry, as the client makes it (a character got one with its character component)
	const auto id = state.GetComponentID(eReplicaComponentType::PLAYER_FORCED_MOVEMENT, -1);
	if (id > -1 && !entity.HasComponent(eReplicaComponentType::PLAYER_FORCED_MOVEMENT)) entity.AddComponent<PlayerForcedMovementComponent>(id);
}

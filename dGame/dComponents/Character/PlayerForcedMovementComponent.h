#pragma once

#include "Entity.h"
#include "Component.h"
#include "eReplicaComponentType.h"

struct ObjectLoadState;

namespace GameMessages {
	struct ClientRailMovementReady;
	struct CancelRailMovement;
	template<typename Msg> struct NetGameMsgEvent;
}

/**
 * Component that handles player forced movement
  *
 */
class PlayerForcedMovementComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PLAYER_FORCED_MOVEMENT;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	/**
	 * Constructor for this component
	 * @param parent parent that contains this component
	 */
	PlayerForcedMovementComponent(Entity* parent, const int32_t componentID);
	~PlayerForcedMovementComponent() override;

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	// The player's client has played the rail's start and wants the movement to begin: the rail they are on starts it.
	// Only the player's own client says this (the message is for its player).
	bool MsgClientRailMovementReady(GameMessages::NetGameMsgEvent<GameMessages::ClientRailMovementReady>& event);

	// The player's client has ended its rail movement (at the end of a rail, or when it is cut short, e.g. by a death):
	// the rail they were on lets them go. Only the player's own client says this. (It is sent without a ride too, e.g. on
	// a respawn.)
	bool MsgCancelRailMovement(GameMessages::NetGameMsgEvent<GameMessages::CancelRailMovement>& event);

	/**
	 * @brief Set the Player On Rail object
	 *
	 * @param value if the player is on a rail
	 */
	void SetPlayerOnRail(bool value) { m_PlayerOnRail = value; m_DirtyInfo = true; }

	/**
	 * @brief Set the Show Billboard object
	 *
	 * @param value if the billboard should be shown
	 */
	void SetShowBillboard(bool value) { m_ShowBillboard = value; m_DirtyInfo = true; }

	/**
	 * Writes the on rail and billboard block in the next update even though neither changed
	 */
	void RewriteInfo() { m_DirtyInfo = true; }

	/**
	 * @brief Get the Player On Rail object
	 *
	 * @return true
	 * @return false
	 */

	 /**
	  * @brief Get the Player On Rail object
	  *
	  * @return true
	  * @return false
	  */
	bool GetPlayerOnRail() { return m_PlayerOnRail; }
	bool GetShowBillboard() { return m_ShowBillboard; }

private:
	/**
	 * whether the info is dirty
	 */
	bool m_DirtyInfo = false;

	/**
	 * whether the player is on a rail
	 */
	bool m_PlayerOnRail = false;

	/**
	 * whether the billboard should be showing; shown unless a rail hides it (the client starts it shown, live wrote
	 * it set, and a client hearing it unset detaches the player's shadow)
	 */
	bool m_ShowBillboard = true;

};

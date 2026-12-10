#pragma once

#include "BitStream.h"
#include "Entity.h"
#include "Component.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct Die;
	struct DismountComplete;
	struct AcknowledgePossession;
	struct ReadyForUpdates;
}

// possession types
enum class ePossessionType : uint8_t {
	NO_POSSESSION = 0,
	ATTACHED_VISIBLE,
	NOT_ATTACHED_VISIBLE,
	NOT_ATTACHED_NOT_VISIBLE,
};

/**
 * Represents an entity that can posess other entities. Generally used by players to drive a car.
 */
class PossessorComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::POSSESSOR;

	PossessorComponent(Entity* parent, const int32_t componentID);
	~PossessorComponent() override;

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	/**
	 * @brief Mounts the entity
	 *
	 * @param mount Entity to be mounted
	 */
	void Mount(Entity* mount);

	/**
	 * @brief Dismounts the entity
	 *
	 * @param mount Entity to be dismounted
	 * @param forceDismount Should we forcibly dismount the entity
	 */
	void Dismount(Entity* mount, bool forceDismount = false);

	/**
	 * @brief Handles the client's DismountComplete: finishes a dismount started by Dismount
	 *
	 * @param mountId The object ID of the mount the client finished dismounting
	 */
	void OnDismountComplete(const LWOOBJID mountId);

	// The player's client finished dismounting (mountID empty: nothing was possessed). Only the player that sent it.
	bool MsgDismountComplete(GameMessages::NetGameMsgEvent<GameMessages::DismountComplete>& event);
	// The possessor died: it gets off what it rides (the client has no death dismount: the server's)
	bool MsgDie(GameMessages::NetGameMsgEvent<GameMessages::Die>& event);

	// The player's client has taken the possession: the player and the possessed object are sent again. Only the
	// player that sent it.
	bool MsgAcknowledgePossession(GameMessages::NetGameMsgEvent<GameMessages::AcknowledgePossession>& event);

	/**
	 * The player gets in once their client has the possessable: the possessor goes on the possessable, then on the
	 * player, in the updates after the client said it is ready for the possessable's updates (live: a race car was
	 * constructed without its driver, who got in after their client loaded it; the client drops updates for an object
	 * it is still loading)
	 * @param possessable the object to get in
	 * @param type how the player is attached to it
	 */
	void PossessWhenReady(LWOOBJID possessable, ePossessionType type);

	// The client finished loading an object: the possessable waiting for it is possessed
	bool MsgReadyForUpdates(GameMessages::NetGameMsgEvent<GameMessages::ReadyForUpdates>& event);

	/**
	 * Sets the ID that this entity is possessing
	 * @param value The ID that this entity is possessing
	 */
	void SetPossessable(LWOOBJID value) { m_Possessable = value; m_DirtyPossesor = true; }

	/**
	 * Returns the entity that this entity is currently posessing
	 * @return The entity that this entity is currently posessing
	 */
	LWOOBJID GetPossessable() const { return m_Possessable; }

	/**
	 * Sets if we are busy dismounting
	 * @param value If we are busy dismounting
	 */
	void SetIsDismounting(bool value) { m_IsDismounting = value; }

	/**
	 * Returns if we are busy dismounting
	 * @return If we are busy dismounting
	 */
	bool GetIsDismounting() const { return m_IsDismounting; }

	/**
	 * Sets the possesible type that's currently used, merely used by the shooting gallery if it's 0
	 * @param value The possesible type to set
	 */
	void SetPossessableType(ePossessionType value) { m_PossessableType = value; m_DirtyPossesor = true; }

	ePossessionType GetPossessableType() const { return m_PossessableType; }


	/**
	 * Gets the object ID of the mount item that is being used
	 * @return The object ID of the mount item that is being used
	 */
	LWOOBJID GetMountItemID() const { return m_MountItemID; }

	/**
	 * Sets the object ID of the mount item that is being used
	 * @param m_MountItemID The object ID of the mount item that is being used
	 */
	void SetMountItemID(LWOOBJID mountItemID) { m_MountItemID = mountItemID; }

private:

	/**
	 * The ID of the entity this entity is possessing (e.g. the ID of a car)
	 */
	LWOOBJID m_Possessable = LWOOBJID_EMPTY;

	/**
	 * @brief possessable type
	 *
	 */
	ePossessionType m_PossessableType = ePossessionType::NO_POSSESSION;

	/**
	 * @brief If the possessor is dirty
	 *
	 */
	bool m_DirtyPossesor = false;

	/**
	 * @brief If the possessor is busy dismounting
	 *
	 */
	bool m_IsDismounting = false;

	/**
	 * Mount Item ID
	 */
	LWOOBJID m_MountItemID = LWOOBJID_EMPTY;

	// The possessable the player gets in once their client has it, and how they are attached to it
	LWOOBJID m_PendingPossessable = LWOOBJID_EMPTY;
	ePossessionType m_PendingPossessionType = ePossessionType::NO_POSSESSION;
};

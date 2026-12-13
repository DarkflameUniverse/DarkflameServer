#pragma once

#include "BitStream.h"
#include "Entity.h"
#include "Component.h"
#include "Item.h"
#include "PossessorComponent.h"
#include "eAnimationFlags.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct ModifyPlayerZoneStatistic;
	struct GetPossessor;
	struct SetGhostReferencePosition;
	struct ToggleGhostReferenceOverride;
}

/**
 * Represents an entity that can be controlled by some other entity, generally used by cars to indicate that some
 * player is controlling it.
 */
class PossessableComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::POSSESSABLE;

	PossessableComponent(Entity* parentEntity, const int32_t componentID);

	void LoadDataFromTemplate() override;

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	/**
	 * @brief dismounts the Entity
	 */
	void Dismount();

	/**
	 * Sets the possessor of this Entity
	 * @param value the ID of the possessor to set
	 */
	// A possessor leaving tells a launcher on the object (its use ends) and drops the skill set skills it had
	void SetPossessor(LWOOBJID value);

	/**
	 * Returns the possessor of this Entity
	 * @return the possessor of this Entity
	 */
	LWOOBJID GetPossessor() const { return m_Possessor; };
	bool MsgGetPossessor(GameMessages::GetPossessor& msg);

	/**
	 * Sets the animation Flag of the possessable
	 * @param value the animation flag to set to
	 */
	void SetAnimationFlag(eAnimationFlags value) { m_AnimationFlag = value; m_DirtyPossessable = true; };

	/**
	 * Returns the possession type of this Entity
	 * @return the possession type of this Entity
	 */
	ePossessionType GetPossessionType() const { return m_PossessionType; };

	/**
	 * Returns if the Entity should deposses on hit
	 * @return if the Entity should deposses on hit
	 */
	bool GetDepossessOnHit() const { return m_DepossessOnHit; };

	/**
	 * Returns the skill set ID for this possessable (0 = no skill set)
	 * @return the skill set ID
	 */
	// The skill set its possessor gets: a launcher's, from its skill load out, while one is in use; else its own
	// (PossessableComponent's skillSet)
	int32_t GetSkillSet() const;

	/**
	 * Forcibly depossess the Entity
	 */
	void ForceDepossess() { m_ImmediatelyDepossess = true; m_DirtyPossessable = true; };

	/**
	 * Set if the parent entity was spawned from an item
	 * @param value if the parent entity was spawned from an item
	 */
	void SetIsItemSpawned(bool value) { m_ItemSpawned = value; };

	/**
	 * Returns if the parent entity was spawned from an item
	 * @return if the parent entity was spawned from an item
	 */
	LWOOBJID GetIsItemSpawned() const { return m_ItemSpawned; };

	/**
	 * Handles a RequestUse by some other entity, if said entity has a Possessor it becomes the possessor
	 * of this entity
	 * @param originator the entity that caused the event to trigger
	 */
	bool OnRequestUse(GameMessages::RequestUseEvent& event);

	// While racing, the client sends the player's zone statistics and ghosting point to the car it drives (2014
	// captures); they are the driver's, so they go on to the driver when the sender's player is it
	bool MsgModifyPlayerZoneStatistic(GameMessages::NetGameMsgEvent<GameMessages::ModifyPlayerZoneStatistic>& event);
	bool MsgSetGhostReferencePosition(GameMessages::NetGameMsgEvent<GameMessages::SetGhostReferencePosition>& event);
	bool MsgToggleGhostReferenceOverride(GameMessages::NetGameMsgEvent<GameMessages::ToggleGhostReferenceOverride>& event);

private:
	// Hands a client's message for this object to the driver's handlers, when the sender's player is the driver
	template<typename Msg>
	bool ForwardToDriver(GameMessages::NetGameMsgEvent<Msg>& event) const;

	/**
	 * @brief Whether the possessor is dirty
	 */
	bool m_DirtyPossessable = true;

	/**
	 * @brief The possessor of this entity, e.g. the entity that controls this entity
	 */
	LWOOBJID m_Possessor = LWOOBJID_EMPTY;

	/**
	 * @brief The type of possesstion to use on this entity
	 */
	ePossessionType m_PossessionType = ePossessionType::NO_POSSESSION;

	/**
	 * @brief Should the possessable be dismount on hit
	 */
	bool m_DepossessOnHit = false;

	/**
	 * @brief What animaiton flag to use
	 *
	 */
	eAnimationFlags m_AnimationFlag = eAnimationFlags::IDLE_NONE;

	/**
	 * @brief Should this be immediately depossessed
	 *
	 */
	bool m_ImmediatelyDepossess = false;

	/**
	 * @brief Whether the parent entity was spawned from an item
	 *
	 */
	bool m_ItemSpawned = false;

	/**
	 * @brief Skill set ID from PossessableComponent CDClient table (0 = none)
	 */
	int32_t m_SkillSet = 0;
};

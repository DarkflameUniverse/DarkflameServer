#pragma once

#include "Component.h"
#include "dCommonVars.h"
#include "eReplicaComponentType.h"

/**
 * A choice build: a player picks one of its selections (quickbuilds), and the pick is built in its place.
 */
class ChoiceBuildComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::CHOICE_BUILD;

	// The client's states
	enum class eState : uint32_t {
		WAITING = 0,
		BUILDING = 1,
	};

	ChoiceBuildComponent(Entity* const parent, const int32_t componentID);

	/**
	 * Writes a dirty flag, then the state, the pick and the user. A construction always has them, an update
	 * only after a change.
	 */
	void Serialize(RakNet::BitStream& outBitStream, bool isConstruction) override;

	[[nodiscard]] eState GetState() const noexcept { return m_State; }
	[[nodiscard]] LWOOBJID GetChildObject() const noexcept { return m_ChildObject; }
	[[nodiscard]] LWOOBJID GetUserID() const noexcept { return m_UserID; }

	/**
	 * Sets what the clients are told with the next update. The caller serializes the entity.
	 * @param state The new state
	 * @param childObject The pick, LWOOBJID_EMPTY for none
	 * @param userID The player using the choice build, LWOOBJID_EMPTY for none
	 */
	void SetState(const eState state, const LWOOBJID childObject, const LWOOBJID userID);

private:
	eState m_State{ eState::WAITING };

	// The quickbuild the choice build spawned, none while waiting
	LWOOBJID m_ChildObject{ LWOOBJID_EMPTY };

	// The player with the choice window open, then the player building the pick
	LWOOBJID m_UserID{ LWOOBJID_EMPTY };

	bool m_Dirty{};
};

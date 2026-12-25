#pragma once

#include "Component.h"
#include "dCommonVars.h"
#include "eReplicaComponentType.h"

#include <vector>

namespace GameMessages {
	struct ChildRemoved;
}

/**
 * A choice build: a player picks one of its selections (quickbuilds), and the pick is built in its place.
 *
 * A player who uses it and has the imagination override becomes its user, and their choice window opens. Closing
 * the window, or a pick they can no longer make, lets the user go, and another player can take over from a user who
 * has walked out of range. Confirming a pick spawns it as the choice build's child, where the choice build
 * stands, and starts its quickbuild for the user at once. A pick with no quickbuild is placed already built. The
 * choice build is then building until the pick is gone (its quickbuild reset or it was smashed), after which it
 * waits again with no pick and no user.
 */
class ChoiceBuildComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::CHOICE_BUILD;

	// The client's states
	enum class eState : uint32_t {
		WAITING = 0,
		BUILDING = 1,
	};

	// How close a player has to be to use the choice build or confirm a pick
	static constexpr float INTERACTION_DISTANCE = 16.0f;

	ChoiceBuildComponent(Entity* const parent, const int32_t componentID);

	/**
	 * Writes a dirty flag, then the state, the pick and the user. A construction always has them, an update
	 * only after a change.
	 */
	void Serialize(RakNet::BitStream& outBitStream, bool isConstruction) override;

	/**
	 * Sends the real state once clients have been told the choice build is building to clear their previews
	 */
	void Update(float deltaTime) override;

	/**
	 * A player used the choice build: makes them its user and opens their choice window
	 * @param originator The entity that used it
	 */
	void OnUse(Entity* originator) override;

	/**
	 * The user picked one of the selections: spawns it and starts its quickbuild for them, or places it built if
	 * it has no quickbuild
	 * @param sender The player who sent the pick
	 * @param index The pick's index in the selections
	 */
	void OnSelectionConfirmed(Entity& sender, const uint32_t index);

	/**
	 * A player closed the choice window without a pick: lets them go if they are the user
	 * @param sender The player who closed it
	 */
	void OnActivityExit(const Entity& sender);

	[[nodiscard]] eState GetState() const noexcept { return m_State; }
	[[nodiscard]] LWOOBJID GetChildObject() const noexcept { return m_ChildObject; }
	[[nodiscard]] LWOOBJID GetUserID() const noexcept { return m_UserID; }
	[[nodiscard]] const std::vector<LOT>& GetSelections() const noexcept { return m_Selections; }

	// -1 means no check
	[[nodiscard]] int32_t GetImaginationOverride() const noexcept { return m_ImaginationOverride; }

	/**
	 * Sets what the clients are told with the next update. The caller serializes the entity.
	 * @param state The new state
	 * @param childObject The pick, LWOOBJID_EMPTY for none
	 * @param userID The player using the choice build, LWOOBJID_EMPTY for none
	 */
	void SetState(const eState state, const LWOOBJID childObject, const LWOOBJID userID);

private:
	// The pick is gone: the choice build waits again
	bool OnChildRemoved(GameMessages::ChildRemoved& msg);

	// The pick was built: the choice build's handlers hear ChoicebuildComplete
	void OnPickBuilt(const uint32_t index, const LWOOBJID builder) const;

	/**
	 * Clicking a selection shows its preview to the user, but closing the window doesn't remove it. Clients remove it
	 * only when the choice build goes from building to waiting, so the next update says it is building and the one
	 * after it has the real state.
	 */
	void ClearPreviews();

	[[nodiscard]] bool IsInRange(const Entity& player) const;

	// Whether the player has the imagination the override asks for
	[[nodiscard]] bool CanAfford(const Entity& player) const;

	// The LOTs a player picks from
	std::vector<LOT> m_Selections;

	int32_t m_ImaginationOverride{ -1 };

	eState m_State{ eState::WAITING };

	// The quickbuild the choice build spawned, none while waiting
	LWOOBJID m_ChildObject{ LWOOBJID_EMPTY };

	// The player with the choice window open, then the player building the pick
	LWOOBJID m_UserID{ LWOOBJID_EMPTY };

	bool m_Dirty{};

	// The next update says the choice build is building, so clients remove their previews
	bool m_ClearingPreviews{};

	// The update that cleared the previews went out, and the real state is still to be sent
	bool m_SendRealState{};
};

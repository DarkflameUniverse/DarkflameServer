#ifndef CHOICEBUILDCOMPONENT_H
#define CHOICEBUILDCOMPONENT_H

#include "BitStream.h"
#include "Component.h"
#include "dCommonVars.h"
#include "eReplicaComponentType.h"

#include <vector>

namespace GameMessages {
	struct RequestUseEvent;
	struct ChildRemoved;
	struct ChoiceBuildSelectionConfirmed;
	struct RequestActivityExit;
	template<typename Msg> struct NetGameMsgEvent;
}

/**
 * Choice build (LOTs 5668, 6414, 6462, 7002, 16205): a player picks one of its selections (quickbuilds), and the pick is
 * built in its place.
 *
 * Using it: the player needs the imagination override (none: no check); the choice build takes them as its user, sends
 * them to every client and opens the player's choice window (EnableActivity). Closing the window sends
 * RequestActivityExit (the user goes); confirming sends ChoiceBuildSelectionConfirmed with the pick's index.
 * The pick is spawned as the choice build's child, where it stands, with is_ChoiceBuild, and its quickbuild starts for
 * the user at once (every client in range asks for that with RebuildStart when the pick shows up; the server has already
 * started it, so those are not read). The choice build is then building (hidden on the clients) until the pick is gone
 * (its quickbuild reset or it was smashed); then it waits again, with no pick and no user.
 * When the pick is built, the choice build's scripts hear ChoicebuildComplete (the index and the builder).
 *
 * Imagination: the client only checks the override when the player uses it. The server checks it too, and the pick's
 * quickbuild takes its own take_imagination as any quickbuild does; the override is not charged on top (whether live
 * charged it is not known).
 */
class ChoiceBuildComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::CHOICE_BUILD;

	// The client's states (its constructor starts at Waiting)
	enum class eState : uint32_t {
		Waiting = 0,
		Building = 1,
	};

	ChoiceBuildComponent(Entity* parent, const int32_t componentID);

	// The ChoiceBuildComponent row: the selections and the imagination override
	void LoadDataFromTemplate() override;
	// The level's imaginationoverride wins over the row's
	void LoadConfigData() override;

	// In constructions and updates alike: a flag, then the state (u32), the built object (u64) and the user (u64).
	// A construction always carries them, an update after a change only.
	void Serialize(RakNet::BitStream& outBitStream, const bool isConstruction) override;

	eState GetState() const { return m_State; }
	LWOOBJID GetChildObject() const { return m_ChildObject; }
	LWOOBJID GetUserID() const { return m_UserID; }
	const std::vector<LOT>& GetSelections() const { return m_Selections; }
	// -1: no check
	int32_t GetImaginationOverride() const { return m_ImaginationOverride; }

	// Changes what the clients are told with the next update (the caller serializes the object)
	void SetState(const eState state, const LWOOBJID childObject, const LWOOBJID userID) {
		m_State = state;
		m_ChildObject = childObject;
		m_UserID = userID;
		m_Dirty = true;
	}

	// Whether the player has the imagination the override asks for
	bool CanAfford(const Entity& player) const;

	bool OnRequestUse(GameMessages::RequestUseEvent& event);
	bool MsgChoiceBuildSelectionConfirmed(GameMessages::NetGameMsgEvent<GameMessages::ChoiceBuildSelectionConfirmed>& event);
	bool MsgRequestActivityExit(GameMessages::NetGameMsgEvent<GameMessages::RequestActivityExit>& event);
	bool MsgChildRemoved(GameMessages::ChildRemoved& msg);

	// The pick was built: the scripts hear ChoicebuildComplete
	void OnPickBuilt(const uint32_t index, const LWOOBJID builder);

private:
	// No pick, no user: the choice build shows again on the clients
	void BackToWaiting();

	std::vector<LOT> m_Selections;

	int32_t m_ImaginationOverride = -1;

	eState m_State = eState::Waiting;

	// The object the choice build made, none while waiting
	LWOOBJID m_ChildObject = LWOOBJID_EMPTY;

	// The player using the choice build: the one with the window open, then the one building the pick
	LWOOBJID m_UserID = LWOOBJID_EMPTY;

	bool m_Dirty = false;
};

#endif // CHOICEBUILDCOMPONENT_H

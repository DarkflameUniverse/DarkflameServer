#ifndef ARCADECOMPONENT_H
#define ARCADECOMPONENT_H

#include "Component.h"
#include "dCommonVars.h"
#include "eReplicaComponentType.h"

#include <set>

namespace GameMessages {
	struct CollisionPhantom;
}

/**
 * The jetpack pad (29, named arcade here; the client's table is JetPackPadComponent). The client does the pad's work:
 * it spawns the blocker and warning volume itself, checks the player's distance from the pad, warns and turns the
 * jetpack off. The server only starts a player on the pad (AddPlayerJetPackPad) and tells the player's other pads to
 * let go when the pad changes (JetPackPadEntered). The client reads no replica data for it.
 */
class ArcadeComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::ARCADE;

	ArcadeComponent(Entity* parent, const int32_t componentID);

	void Startup() override;
	void OnEnterScope(Entity& player) override;
	void OnLeaveScope(Entity& player) override;

	// Starts the player on this pad: the pad's own client gets AddPlayerJetPackPad, and when the player was on
	// another pad, everyone gets JetPackPadEntered so that pad lets go. Nothing is sent when the player is already on it.
	void AddPlayer(Entity& player);

	// Whether the player was started on this pad and hasn't moved to another one
	bool HasPlayer(LWOOBJID player) const { return m_Players.contains(player); }

	// The row, as the client reads it: a pad with a blocker has no distances
	float GetXDistance() const { return m_XDistance; }
	float GetYDistance() const { return m_YDistance; }
	float GetWarnDistance() const { return m_WarnDistance; }
	LOT GetLotBlocker() const { return m_LotBlocker; }
	LOT GetLotWarningVolume() const { return m_LotWarningVolume; }

private:
	bool MsgCollisionPhantom(GameMessages::CollisionPhantom& msg);

	// The players started on this pad
	std::set<LWOOBJID> m_Players;

	float m_XDistance{ 0.0f };
	float m_YDistance{ 0.0f };
	float m_WarnDistance{ 15.0f };
	LOT m_LotBlocker{ LOT_NULL };
	LOT m_LotWarningVolume{ LOT_NULL };
};

#endif // ARCADECOMPONENT_H

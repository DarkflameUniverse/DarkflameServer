#include "ArcadeComponent.h"

#include "CDClientManager.h"
#include "CDJetPackPadComponentTable.h"
#include "Entity.h"
#include "EntityManager.h"
#include "MovementMessages.h"
#include "ScriptMessages.h"

ArcadeComponent::ArcadeComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	if (const auto* const row = CDClientManager::GetTable<CDJetPackPadComponentTable>()->GetByID(componentID)) {
		m_XDistance = row->xDistance;
		m_YDistance = row->yDistance;
		m_WarnDistance = row->warnDistance;
		m_LotBlocker = row->lotBlocker;
		m_LotWarningVolume = row->lotWarningVolume;
	}
	// The client: a pad with a blocker works by its blocker alone
	if (m_LotBlocker != LOT_NULL) {
		m_XDistance = 0.0f;
		m_YDistance = 0.0f;
		m_WarnDistance = 0.0f;
	}
}

void ArcadeComponent::Startup() {
	RegisterMsg(&ArcadeComponent::MsgCollisionPhantom);
}

// The trigger is inferred, not confirmed by the client: the client has nothing that starts a player on a pad, and the
// pads have no script, only their phantom volume, so a player is started when they step into it.
bool ArcadeComponent::MsgCollisionPhantom(GameMessages::CollisionPhantom& msg) {
	if (!msg.other || !msg.other->IsPlayer()) return false;
	AddPlayer(*msg.other);
	return true;
}

void ArcadeComponent::AddPlayer(Entity& player) {
	const auto playerID = player.GetObjectID();
	if (m_Players.contains(playerID)) return;

	bool changedPad = false;
	for (auto* const other : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::ARCADE)) {
		if (other == m_Parent) continue;
		auto* const pad = other->GetComponent<ArcadeComponent>();
		if (pad && pad->m_Players.erase(playerID) > 0) changedPad = true;
	}
	m_Players.insert(playerID);

	GameMessages::AddPlayerJetPackPad add;
	add.target = m_Parent->GetObjectID();
	add.playerID = playerID;
	add.SendToClient(player.GetSystemAddress());

	if (changedPad) {
		GameMessages::JetPackPadEntered entered;
		entered.target = playerID;
		entered.padID = m_Parent->GetObjectID();
		entered.playerID = playerID;
		entered.Send(UNASSIGNED_SYSTEM_ADDRESS);
	}
}

// A pad the player's client makes anew (a login, or the pad coming back into view) has no players yet
void ArcadeComponent::OnEnterScope(Entity& player) {
	m_Players.erase(player.GetObjectID());
}

// The client's pad lets the player go when it leaves the player's view
void ArcadeComponent::OnLeaveScope(Entity& player) {
	m_Players.erase(player.GetObjectID());
}

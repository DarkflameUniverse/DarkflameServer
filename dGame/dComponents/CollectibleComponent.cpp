#include "CollectibleComponent.h"

#include "MissionComponent.h"
#include "dServer.h"
#include "Amf3.h"
#include "CDClientManager.h"
#include "CDCollectibleComponentTable.h"
#include "CDMissionsTable.h"
#include "eMissionState.h"
#include "Entity.h"
#include "ObjectLoadState.h"
#include "DestroyableComponent.h"
#include "EntityManager.h"
#include "Game.h"
#include "MissionMessages.h"
#include "eMissionTaskType.h"

CollectibleComponent::CollectibleComponent(Entity* parentEntity, const int32_t componentID, const int32_t collectibleId) :
	Component(parentEntity, componentID), m_CollectibleId(collectibleId) {
	RegisterMsg(&CollectibleComponent::MsgGetObjectReportInfo);
	RegisterMsg(&CollectibleComponent::MsgHasBeenCollected);
}

// The CollectibleComponent row
void CollectibleComponent::LoadDataFromTemplate() {
	const auto* const row = CDClientManager::GetTable<CDCollectibleComponentTable>()->GetByID(m_ComponentID);
	if (row) m_RequirementMission = row->requirementMission;
}

bool CollectibleComponent::CountsFor(const Entity& player) const {
	if (m_RequirementMission <= 0) return true;
	bool found = false;
	const auto& mission = CDClientManager::GetTable<CDMissionsTable>()->GetByMissionID(m_RequirementMission, found);
	// Not a mission (rows with 66666666), or an achievement: nothing to accept first
	if (!found || !mission.isMission) return true;

	const auto* const missionComponent = player.GetComponent<MissionComponent>();
	if (!missionComponent) return false;
	switch (missionComponent->GetMissionState(m_RequirementMission)) {
	case eMissionState::ACTIVE:
	case eMissionState::READY_TO_COMPLETE:
	case eMissionState::COMPLETE_ACTIVE:
	case eMissionState::COMPLETE_READY_TO_COMPLETE:
		return true;
	default:
		return false;
	}
}

// LWOCollectibleComponent::Deserialize reads the id on construction only
void CollectibleComponent::Serialize(RakNet::BitStream& outBitStream, bool isConstruction) {
	if (isConstruction) outBitStream.Write(GetCollectibleId());
}

bool CollectibleComponent::MsgGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportMsg) {
	auto& cmptType = reportMsg.info->PushDebug("Collectible");
	auto collectibleID = static_cast<uint32_t>(m_CollectibleId) + static_cast<uint32_t>(Game::server->GetZoneID() << 8);

	cmptType.PushDebug<AMFIntValue>("Component ID") = GetComponentID();

	cmptType.PushDebug<AMFIntValue>("Collectible ID") = GetCollectibleId();
	cmptType.PushDebug<AMFIntValue>("Requirement mission") = m_RequirementMission;
	cmptType.PushDebug<AMFIntValue>("Mission Tracking ID (for save data)") = collectibleID;

	auto* localCharEntity = Game::entityManager->GetEntity(reportMsg.clientID);
	bool collected = false;
	if (localCharEntity) {
		auto* missionComponent = localCharEntity->GetComponent<MissionComponent>();

		if (m_CollectibleId != 0) {
			collected = missionComponent->HasCollectible(collectibleID);
		}
	}

	cmptType.PushDebug<AMFBoolValue>("Has been collected") = collected;
	return true;
}

void CollectibleComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	if (state.GetComponentID(eReplicaComponentType::COLLECTIBLE) > 0) {
		entity.AddComponent<CollectibleComponent>(state.GetComponentID(eReplicaComponentType::COLLECTIBLE), entity.GetVarAs<int32_t>(u"collectible_id"));
		// The client makes a collectible's destroyable right after it when there is none
		if (!entity.HasComponent(eReplicaComponentType::DESTROYABLE)) entity.AddComponent<DestroyableComponent>(-1);
	}
}

bool CollectibleComponent::MsgHasBeenCollected(GameMessages::NetGameMsgEvent<GameMessages::HasBeenCollected>& event) {
	Entity* const player = Game::entityManager->GetEntity(event.msg.playerID);
	if (!player || m_CollectibleId == 0) return false;
	// A client reports its own player collecting it
	if (event.IsFromClient() && player != event.sender) return false;

	// Collectibles of a mission to accept only count while the player has it
	if (!CountsFor(*player)) return true;

	MissionComponent* missionComponent = static_cast<MissionComponent*>(player->GetComponent(eReplicaComponentType::MISSION));
	if (missionComponent) {
		missionComponent->Progress(eMissionTaskType::COLLECTION, m_Parent->GetLOT(), m_Parent->GetObjectID());
	}
	return true;
}


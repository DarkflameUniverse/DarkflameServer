#include "SpawnerComponent.h"

#include "Entity.h"
#include "Game.h"
#include "Spawner.h"
#include "SpawnerMessages.h"
#include "dZoneManager.h"

SpawnerComponent::SpawnerComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&SpawnerComponent::MsgSpawnerActivate);
	RegisterMsg(&SpawnerComponent::MsgSpawnerDeactivate);
	RegisterMsg(&SpawnerComponent::MsgSpawnerReset);
	RegisterMsg(&SpawnerComponent::MsgSpawnerDestroyObjects);
	RegisterMsg(&SpawnerComponent::MsgSpawnerIsActive);
	RegisterMsg(&SpawnerComponent::MsgSpawnerGetTotalSpawned);
	RegisterMsg(&SpawnerComponent::MsgSpawnerGetCurrentSpawned);
	RegisterMsg(&SpawnerComponent::MsgSpawnerGetNumToMaintain);
	RegisterMsg(&SpawnerComponent::MsgSpawnerGetNumNodes);
	RegisterMsg(&SpawnerComponent::MsgSpawnerSetNumToMaintain);
	RegisterMsg(&SpawnerComponent::MsgSpawnerSetMaxToSpawn);
	RegisterMsg(&SpawnerComponent::MsgSpawnerGetMaxToSpawn);
	RegisterMsg(&SpawnerComponent::MsgSpawnerGetRespawnTime);
	RegisterMsg(&SpawnerComponent::MsgSpawnerSetRespawnTime);
	RegisterMsg(&SpawnerComponent::MsgSpawnerGetAllObjectIDsSpawned);
	RegisterMsg(&SpawnerComponent::MsgSpawnerSpawnNewAtIndex);
	RegisterMsg(&SpawnerComponent::MsgSpawnerSetSpawnTemplateID);
	RegisterMsg(&SpawnerComponent::MsgSpawnerGetSpawnTemplateID);
	RegisterMsg(&SpawnerComponent::MsgGetPositionOfSpawner);
	RegisterMsg(&SpawnerComponent::MsgGetRotationOfSpawner);
	RegisterMsg(&SpawnerComponent::MsgNotifySpawnerOfDeath);
}

// The zone manager stops indexing the spawner before it goes with the object
SpawnerComponent::~SpawnerComponent() {
	if (m_Spawner && Game::zoneManager) Game::zoneManager->ForgetSpawner(m_Parent->GetObjectID(), m_Spawner.get());
}

void SpawnerComponent::SetSpawner(std::unique_ptr<Spawner> spawner) {
	m_Spawner = std::move(spawner);
	// A spawner object is never sent to anyone and runs its spawner every frame: it must never sleep (ghosting puts an
	// object no player sees to sleep)
	m_Parent->SetIsGhostingCandidate(false);
}

void SpawnerComponent::Run(const float deltaTime) {
	if (m_Spawner) m_Spawner->Update(deltaTime);
}

// bUseRespawnTime is not acted on: the spawner's pending timers start over either way
bool SpawnerComponent::MsgSpawnerActivate(GameMessages::SpawnerActivate& msg) {
	if (!m_Spawner) return false;
	msg.bSpawnerWasAlreadyActive = m_Spawner->GetIsActive();
	m_Spawner->Activate();
	msg.bSpawnerNotOnSpawnTimer = !m_Spawner->IsOnSpawnTimer();
	return true;
}

bool SpawnerComponent::MsgSpawnerDeactivate(GameMessages::SpawnerDeactivate& msg) {
	if (!m_Spawner) return false;
	m_Spawner->Deactivate();
	return true;
}

// bUseRespawnTime is not acted on: a reset spawner spawns what it maintains at its next update
bool SpawnerComponent::MsgSpawnerReset(GameMessages::SpawnerReset& msg) {
	if (!m_Spawner) return false;
	msg.bSpawnerResetCount = m_Spawner->GetCurrentSpawned();
	m_Spawner->Reset();
	msg.bSpawnerNotOnSpawnTimer = !m_Spawner->IsOnSpawnTimer();
	return true;
}

bool SpawnerComponent::MsgSpawnerDestroyObjects(GameMessages::SpawnerDestroyObjects& msg) {
	if (!m_Spawner) return false;
	m_Spawner->DestroyAllEntities(msg.bDieSilent ? eKillType::SILENT : eKillType::VIOLENT);
	return true;
}

bool SpawnerComponent::MsgSpawnerIsActive(GameMessages::SpawnerIsActive& msg) {
	if (!m_Spawner) return false;
	msg.bActive = m_Spawner->GetIsActive();
	return true;
}

bool SpawnerComponent::MsgSpawnerGetTotalSpawned(GameMessages::SpawnerGetTotalSpawned& msg) {
	if (!m_Spawner) return false;
	msg.iSpawned = m_Spawner->GetAmountSpawned();
	return true;
}

bool SpawnerComponent::MsgSpawnerGetCurrentSpawned(GameMessages::SpawnerGetCurrentSpawned& msg) {
	if (!m_Spawner) return false;
	msg.iSpawned = m_Spawner->GetCurrentSpawned();
	return true;
}

bool SpawnerComponent::MsgSpawnerGetNumToMaintain(GameMessages::SpawnerGetNumToMaintain& msg) {
	if (!m_Spawner) return false;
	msg.uiNum = m_Spawner->m_Info.amountMaintained;
	return true;
}

bool SpawnerComponent::MsgSpawnerGetNumNodes(GameMessages::SpawnerGetNumNodes& msg) {
	if (!m_Spawner) return false;
	msg.uiNum = static_cast<uint32_t>(m_Spawner->m_Info.nodes.size());
	return true;
}

bool SpawnerComponent::MsgSpawnerSetNumToMaintain(GameMessages::SpawnerSetNumToMaintain& msg) {
	if (!m_Spawner) return false;
	m_Spawner->SetNumToMaintain(msg.uiNum);
	return true;
}

bool SpawnerComponent::MsgSpawnerSetMaxToSpawn(GameMessages::SpawnerSetMaxToSpawn& msg) {
	if (!m_Spawner) return false;
	m_Spawner->m_Info.maxToSpawn = msg.iNum;
	return true;
}

bool SpawnerComponent::MsgSpawnerGetMaxToSpawn(GameMessages::SpawnerGetMaxToSpawn& msg) {
	if (!m_Spawner) return false;
	msg.iNum = m_Spawner->m_Info.maxToSpawn;
	return true;
}

bool SpawnerComponent::MsgSpawnerGetRespawnTime(GameMessages::SpawnerGetRespawnTime& msg) {
	if (!m_Spawner) return false;
	msg.fTime = m_Spawner->m_Info.respawnTime;
	return true;
}

bool SpawnerComponent::MsgSpawnerSetRespawnTime(GameMessages::SpawnerSetRespawnTime& msg) {
	if (!m_Spawner) return false;
	m_Spawner->SetRespawnTime(msg.fTime);
	return true;
}

bool SpawnerComponent::MsgSpawnerGetAllObjectIDsSpawned(GameMessages::SpawnerGetAllObjectIDsSpawned& msg) {
	if (!m_Spawner) return false;
	msg.objects = m_Spawner->GetSpawnedObjectIDs();
	return true;
}

bool SpawnerComponent::MsgSpawnerSpawnNewAtIndex(GameMessages::SpawnerSpawnNewAtIndex& msg) {
	if (!m_Spawner || msg.spawnLocIndex < 0) return false;
	m_Spawner->SpawnAtIndex(static_cast<uint32_t>(msg.spawnLocIndex));
	return true;
}

bool SpawnerComponent::MsgSpawnerSetSpawnTemplateID(GameMessages::SpawnerSetSpawnTemplateID& msg) {
	if (!m_Spawner) return false;
	m_Spawner->SetSpawnLot(msg.iObjTemplate);
	return true;
}

bool SpawnerComponent::MsgSpawnerGetSpawnTemplateID(GameMessages::SpawnerGetSpawnTemplateID& msg) {
	if (!m_Spawner) return false;
	msg.iObjTemplate = m_Spawner->GetSpawnLot();
	return true;
}

// The node nodeID of a network, or the first node for -1 or a node it doesn't have
static const SpawnerNode* NodeOf(const Spawner& spawner, const int32_t nodeID) {
	const auto& nodes = spawner.m_Info.nodes;
	if (nodes.empty()) return nullptr;
	if (nodeID >= 0 && static_cast<size_t>(nodeID) < nodes.size()) return nodes[nodeID];
	return nodes.front();
}

bool SpawnerComponent::MsgGetPositionOfSpawner(GameMessages::GetPositionOfSpawner& msg) {
	if (!m_Spawner) return false;
	const auto* const node = NodeOf(*m_Spawner, msg.nodeID);
	msg.pos = node ? node->position : m_Parent->GetPosition();
	return true;
}

bool SpawnerComponent::MsgGetRotationOfSpawner(GameMessages::GetRotationOfSpawner& msg) {
	if (!m_Spawner) return false;
	const auto* const node = NodeOf(*m_Spawner, msg.nodeID);
	const auto rotation = node ? node->rotation : m_Parent->GetRotation();
	msg.w = rotation.w;
	msg.x = rotation.x;
	msg.y = rotation.y;
	msg.z = rotation.z;
	return true;
}

bool SpawnerComponent::MsgNotifySpawnerOfDeath(GameMessages::NotifySpawnerOfDeath& msg) {
	if (!m_Spawner) return false;
	m_Spawner->NotifyOfEntityDeath(msg.objectID);
	return true;
}

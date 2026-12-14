#include "Spawner.h"
#include "EntityManager.h"
#include "Logger.h"
#include "Game.h"
#include <sstream>
#include <functional>
#include "GeneralUtils.h"
#include "dZoneManager.h"
#include "SpawnerMessages.h"
#include <algorithm>
#include <ranges>

Spawner::Spawner(const SpawnerInfo& info) {
	m_Info = info;
	m_Active = m_Info.activeOnLoad && info.spawnActivator;
	m_EntityInfo = EntityInfo();
	m_EntityInfo.spawner = this;

	if (!m_Info.emulated) {
		m_EntityInfo.spawnerID = m_Info.spawnerID;
	} else {
		m_EntityInfo.spawnerID = m_Info.emulator;
		m_Info.isNetwork = false;
	}

	m_EntityInfo.lot = m_Info.templateID;
	m_EntityInfo.scale = m_Info.templateScale;
	m_EntityInfo.scene = m_Info.scene;

	m_Start = m_Info.noTimedSpawn;

	int timerCount = m_Info.amountMaintained;

	if (m_Info.amountMaintained > m_Info.nodes.size()) {
		timerCount = m_Info.nodes.size();
	}

	for (int i = 0; i < timerCount; ++i) {
		m_WaitTimes.push_back(m_Info.respawnTime);
	}

	if (m_Info.spawnOnSmashGroupName != "") {
		std::vector<Entity*> spawnSmashEntities = Game::entityManager->GetEntitiesInGroup(m_Info.spawnOnSmashGroupName);
		std::vector<Spawner*> spawnSmashSpawners = Game::zoneManager->GetSpawnersInGroup(m_Info.spawnOnSmashGroupName);
		std::vector<Spawner*> spawnSmashSpawnersN = Game::zoneManager->GetSpawnersByName(m_Info.spawnOnSmashGroupName);
		for (Entity* ssEntity : spawnSmashEntities) {
			m_SpawnSmashFoundGroup = true;
			ssEntity->AddDieCallback([=, this]() {
				Spawn();
				});
		}
		for (Spawner* ssSpawner : spawnSmashSpawners) {
			m_SpawnSmashFoundGroup = true;
			ssSpawner->AddSpawnedEntityDieCallback([=, this]() {
				Spawn();
				});
		}
		for (Spawner* ssSpawner : spawnSmashSpawnersN) {
			m_SpawnSmashFoundGroup = true;
			m_SpawnOnSmashID = ssSpawner ? ssSpawner->m_Info.spawnerID : LWOOBJID_EMPTY;
			// A spawner that only appears on a smash (no_auto_spawn) spawns when an object of the network it names dies.
			// Every such entry in the game's levels names a zone spawner network and has no_auto_spawn but one.
			if (!m_Info.noAutoSpawn) {
				LOG_DEBUG("Spawner %s (LOT %i) names network %s to spawn on smash but has no no_auto_spawn, not linked", m_Info.name.c_str(), m_EntityInfo.lot, m_Info.spawnOnSmashGroupName.c_str());
				continue;
			}
			ssSpawner->AddSpawnedEntityDieCallback([=, this]() {
				Spawn();
				});
		}
	}
}

Entity* Spawner::Spawn() {
	std::vector<SpawnerNode*> freeNodes;
	for (SpawnerNode* node : m_Info.nodes) {
		if (node->entities.size() < node->nodeMax) {
			freeNodes.push_back(node);
		}
	}

	return Spawn(freeNodes);
}

Entity* Spawner::Spawn(const std::vector<SpawnerNode*>& freeNodes, const bool force) {
	Entity* spawnedEntity = nullptr;
	if (force || ((m_Entities.size() < m_Info.amountMaintained) && !freeNodes.empty() && (m_AmountSpawned < m_Info.maxToSpawn || m_Info.maxToSpawn == -1))) {
		// first sum the weights we were provided
		int32_t spawnWeight = 0;
		for (const auto* const node : freeNodes) spawnWeight += node->weight;
		auto chosenWeight = GeneralUtils::GenerateRandomNumber<int32_t>(1, spawnWeight);

		// Default to 0 incase something goes wrong in this calc
		// Roll the spawner nodes based on their weights, higher weights = more likely to spawn
		SpawnerNode* spawnNode = freeNodes[0];
		for (auto* const node : freeNodes) {
			chosenWeight -= node->weight;
			if (chosenWeight <= 0) {
				spawnNode = node;
				break; // we rolled a spawner
			}
		}

		++m_AmountSpawned;
		m_EntityInfo.pos = spawnNode->position;
		m_EntityInfo.rot = spawnNode->rotation;
		m_EntityInfo.settings = spawnNode->config;
		// Spawned objects carry their spawner's name in their config (scripts read spawner_name off them)
		if (!m_Info.name.empty() && !m_EntityInfo.settings.values.contains(u"spawner_name")) {
			m_EntityInfo.settings.Insert<std::u16string>(u"spawner_name", GeneralUtils::UTF8ToUTF16(m_Info.name));
		}
		m_EntityInfo.id = 0;
		m_EntityInfo.spawner = this;

		const auto nodeIt = std::ranges::find(m_Info.nodes, spawnNode);
		const int32_t nodeIndex = nodeIt != m_Info.nodes.end() ? static_cast<int32_t>(nodeIt - m_Info.nodes.begin()) : -1;
		m_EntityInfo.spawnerNodeIndex = nodeIndex;

		if (!m_Info.emulated) {
			m_EntityInfo.spawnerNodeID = spawnNode->nodeID;
			m_EntityInfo.hasSpawnerNodeID = true;
			m_EntityInfo.spawnerID = m_Info.spawnerID;
		}

		spawnedEntity = Game::entityManager->CreateEntity(m_EntityInfo, nullptr);

		spawnedEntity->GetGroups() = m_Info.groups;

		Game::entityManager->ConstructEntity(spawnedEntity);

		m_Entities[spawnedEntity->GetObjectID()] = spawnNode;
		spawnNode->entities.push_back(spawnedEntity->GetObjectID());
		if (m_Entities.size() == m_Info.amountMaintained) {
			m_NeedsUpdate = false;
		}

		// The spawner object hears the object is loaded (the node is -1 when the spawner is not a network)
		GameMessages::SpawnedObjectLoaded loaded;
		loaded.objectID = spawnedEntity->GetObjectID();
		loaded.templateID = spawnedEntity->GetLOT();
		loaded.spawnNode = m_Info.isNetwork ? nodeIndex : -1;
		loaded.Send(m_Info.spawnerID);

		for (const auto& cb : m_EntitySpawnedCallbacks) {
			cb(spawnedEntity);
		}
	}

	return spawnedEntity;
}

void Spawner::AddSpawnedEntityDieCallback(std::function<void()> callback) {
	m_SpawnedEntityDieCallbacks.push_back(callback);
}

void Spawner::AddEntitySpawnedCallback(std::function<void(Entity*)> callback) {
	m_EntitySpawnedCallbacks.push_back(callback);
}

void Spawner::Reset() {
	m_Start = true;
	DestroyAllEntities();
	m_Entities.clear();
	m_AmountSpawned = 0;
	m_NeedsUpdate = true;
}

void Spawner::DestroyAllEntities(const eKillType killType) {
	for (auto* node : m_Info.nodes) {
		for (const auto& element : node->entities) {
			auto* entity = Game::entityManager->GetEntity(element);
			if (entity == nullptr) continue;
			entity->Kill(nullptr, killType);
		}
		node->entities.clear();
	}
}

void Spawner::SoftReset() {
	m_Start = true;
	m_AmountSpawned = 0;
	m_NeedsUpdate = true;
}

void Spawner::SetRespawnTime(const float time) {
	m_Info.respawnTime = time;

	for (size_t i = 0; i < m_WaitTimes.size(); ++i) {
		m_WaitTimes[i] = 0;
	}

	m_Start = true;
	m_NeedsUpdate = true;
}

void Spawner::SetNumToMaintain(const int32_t value) {
	m_Info.amountMaintained = value;
}

void Spawner::Update(const float deltaTime) {
	if (m_Start && m_Active) {
		m_Start = false;

		const auto toSpawn = m_Info.amountMaintained - m_AmountSpawned;
		for (auto i = 0; i < toSpawn; ++i) {
			Spawn();
		}

		m_WaitTimes.clear();

		return;
	}

	if (!m_NeedsUpdate || !m_Active || m_Info.spawnsOnSmash) return;

	for (size_t i = 0; i < m_WaitTimes.size(); ) {
		m_WaitTimes[i] += deltaTime;
		if (m_WaitTimes[i] >= m_Info.respawnTime) {
			m_WaitTimes.erase(m_WaitTimes.begin() + i);

			Spawn();
		} else {
			i++;
		}
	}
}

const std::vector<LWOOBJID> Spawner::GetSpawnedObjectIDs() const {
	std::vector<LWOOBJID> ids;
	ids.reserve(m_Entities.size());
	for (const auto objId : m_Entities | std::views::keys) {
		ids.push_back(objId);
	}
	return ids;
}

void Spawner::NotifyOfEntityDeath(const LWOOBJID& objectID) {
	m_NeedsUpdate = true;
	m_WaitTimes.push_back(0.0f);

	// The object is no longer one of ours before anyone hears of its death: a listener asking how many are left
	// (SpawnerGetCurrentSpawned in the Ninjago spinners) gets 0 when the last one dies
	auto it = m_Entities.find(objectID);
	SpawnerNode* const node = it != m_Entities.end() ? it->second : nullptr;
	if (node) {
		for (size_t i = 0; i < node->entities.size();) {
			if (node->entities[i] && node->entities[i] == objectID)
				node->entities.erase(node->entities.begin() + i);
			else
				i++;
		}
	}
	if (it != m_Entities.end()) m_Entities.erase(it);

	for (const auto& cb : std::vector(m_SpawnedEntityDieCallbacks)) {
		cb();
	}

	if (!node) return;

	// The network this one spawns on the smash of comes back once this object is gone, when none of its objects is
	// left: resetting one that is still there would kill it, and that death spawns this one again (a quickbuild there
	// from the start, the Fire Temple's Blades bouncer, came back every time it fell apart and left one dying under it)
	auto* const spawnOnSmash = Game::zoneManager->GetSpawner(m_SpawnOnSmashID);
	if (spawnOnSmash && spawnOnSmash->m_Entities.empty()) {
		spawnOnSmash->Reset();
	}
}

void Spawner::Activate() {
	m_Active = true;
	m_NeedsUpdate = true;

	for (auto& time : m_WaitTimes) {
		time = 0;
	}
}

void Spawner::SetSpawnLot(const LOT lot) {
	m_EntityInfo.lot = lot;
}

Entity* Spawner::SpawnAtIndex(const uint32_t index) {
	if (index >= m_Info.nodes.size()) return nullptr;
	return Spawn({ m_Info.nodes[index] }, true);
}

int32_t Spawner::GetNodeIndex(const LWOOBJID objectID) const {
	const auto it = m_Entities.find(objectID);
	if (it == m_Entities.end()) return -1;
	for (size_t i = 0; i < m_Info.nodes.size(); i++) {
		if (m_Info.nodes[i] == it->second) return static_cast<int32_t>(i);
	}
	return -1;
}

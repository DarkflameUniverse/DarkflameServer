#ifndef ENTITYMANAGER_H
#define ENTITYMANAGER_H

#include <algorithm>
#include <map>
#include <stack>
#include <vector>
#include <unordered_map>

#include "dCommonVars.h"

class Entity;
struct EntityInfo;
class Player;
class User;
enum class eReplicaComponentType : uint32_t;

namespace GameMessages {
	struct GameMsg;
}

struct SystemAddress;

class EntityManager {
public:
	void Initialize();

	void UpdateEntities(float deltaTime);

	// The game clock: seconds of entity updates since the zone started, and the last update's delta in seconds
	double GetGameTime() const { return m_GameTime; }
	float GetFrameDelta() const { return m_FrameDelta; }
	Entity* CreateEntity(EntityInfo info, User* user = nullptr, Entity* parentEntity = nullptr, bool controller = false, LWOOBJID explicitId = LWOOBJID_EMPTY);
	void DestroyEntity(const LWOOBJID& objectID);
	void DestroyEntity(Entity* entity);
	Entity* GetEntity(const LWOOBJID& objectId) const;
	std::vector<Entity*> GetEntitiesInGroup(const std::string& group);
	std::vector<Entity*> GetEntitiesByComponent(eReplicaComponentType componentType) const;
	std::vector<Entity*> GetEntitiesByLOT(const LOT& lot) const;
	std::vector<Entity*> GetEntitiesByProximity(NiPoint3 reference, float radius) const;
	Entity* GetZoneControlEntity() const;

	// Get spawn point entity by spawn name
	Entity* GetSpawnPointEntity(const std::string& spawnName) const;

	// Get spawn points
	const std::unordered_map<std::string, LWOOBJID>& GetSpawnPointEntities() const;

	//To make it obvious this SHOULD NOT be used outside of debug:
#ifdef _DEBUG
	const std::unordered_map<LWOOBJID, Entity*> GetAllEntities() const { return m_Entities; }
#endif

	// Tests only: makes an entity built without CreateEntity (and still owned by the caller) findable with GetEntity.
	void _addEntity(Entity* entity);
	void _removeEntity(LWOOBJID objectID) { m_Entities.erase(objectID); }

	void ConstructEntity(Entity* entity, const SystemAddress& sysAddr = UNASSIGNED_SYSTEM_ADDRESS);
	void DestructEntity(Entity* entity, const SystemAddress& sysAddr = UNASSIGNED_SYSTEM_ADDRESS);
	void SerializeEntity(Entity* entity);
	void SerializeEntity(const Entity& entity);
	// Whether the object waits for the next serialization; Take also takes it off the queue (tests counting updates)
	bool IsQueuedForSerialization(const LWOOBJID id) const { return std::find(m_EntitiesToSerialize.cbegin(), m_EntitiesToSerialize.cend(), id) != m_EntitiesToSerialize.cend(); }
	bool TakeQueuedSerialization(const LWOOBJID id) { return std::erase(m_EntitiesToSerialize, id) > 0; }

	void ConstructAllEntities(const SystemAddress& sysAddr);
	// Takes every object away from one client, except `except` when given
	void DestructAllEntities(const SystemAddress& sysAddr, LWOOBJID except = LWOOBJID_EMPTY);

	void SetGhostDistanceMax(float value);
	void SetGhostDistanceMin(float value);
	void QueueGhostUpdate(LWOOBJID playerID);
	void UpdateGhosting();
	void UpdateGhosting(Entity* player);
	void CheckGhosting(Entity* entity);
	Entity* GetGhostCandidate(LWOOBJID id) const;

	// Whether player's client has entity: a scene object of a scene its client has loaded (the client loads those
	// itself), or one constructed for it and still there (a ghosting candidate the player observes, or another object
	// constructed for everyone)
	static bool IsSentTo(const Entity& entity, const Entity& player);
	bool GetGhostingEnabled() const;
	bool GetSceneGhosting() const { return m_SceneGhosting; }

	void ScheduleForKill(Entity* entity);

	void ScheduleForDeletion(LWOOBJID entity);

	void FireEventServerSide(Entity* origin, std::string args);

	static bool IsExcludedFromGhosting(LOT lot);

	// Whether ghosting is off in this zone (small worlds, racing and property zones)
	static bool IsGhostingExcludedZone(LWOMAPID mapID);

	// Messaging
	bool SendMessage(GameMessages::GameMsg& msg) const;

private:
	void SerializeEntities();
	void KillEntities();
	void DeleteEntities();

	static std::vector<LWOMAPID> m_GhostingExcludedZones;
	static std::vector<LOT> m_GhostingExcludedLOTs;

	std::unordered_map<LWOOBJID, Entity*> m_Entities;
	// The objects one UpdateEntities pass runs, in object ID order (kept to reuse its memory)
	std::vector<LWOOBJID> m_UpdateOrder;
	std::vector<LWOOBJID> m_EntitiesToKill;
	std::vector<LWOOBJID> m_EntitiesToDelete;
	std::vector<LWOOBJID> m_EntitiesToSerialize;
	std::vector<Entity*> m_EntitiesToGhost;
	std::vector<LWOOBJID> m_PlayersToUpdateGhosting;
	Entity* m_ZoneControlEntity;

	uint16_t m_NetworkIdCounter;
	uint64_t m_SerializationCounter = 0;

	double m_GameTime = 0.0;
	float m_FrameDelta = 0.0f;

	float m_GhostDistanceMinSqaured = 100 * 100;
	float m_GhostDistanceMaxSquared = 150 * 150;
	bool m_GhostingEnabled = true;
	// ghosting_scenes: players get the objects of the scenes their client keeps loaded (ZoneScenes) instead of the
	// ones within the ghosting distances
	bool m_SceneGhosting = false;

	std::stack<uint16_t> m_LostNetworkIds;

	// Map of spawnname to entity object ID
	std::unordered_map<std::string, LWOOBJID> m_SpawnPoints;
};

#endif // ENTITYMANAGER_H

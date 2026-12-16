#ifndef SPAWNERCOMPONENT_H
#define SPAWNERCOMPONENT_H

#include <memory>

#include "Component.h"
#include "eReplicaComponentType.h"

class Spawner;

namespace GameMessages {
	struct SpawnerActivate;
	struct SpawnerDeactivate;
	struct SpawnerReset;
	struct SpawnerDestroyObjects;
	struct SpawnerIsActive;
	struct SpawnerGetTotalSpawned;
	struct SpawnerGetCurrentSpawned;
	struct SpawnerGetNumToMaintain;
	struct SpawnerGetNumNodes;
	struct SpawnerSetNumToMaintain;
	struct SpawnerSetMaxToSpawn;
	struct SpawnerGetMaxToSpawn;
	struct SpawnerGetRespawnTime;
	struct SpawnerSetRespawnTime;
	struct SpawnerGetAllObjectIDsSpawned;
	struct SpawnerSpawnNewAtIndex;
	struct SpawnerSetSpawnTemplateID;
	struct SpawnerGetSpawnTemplateID;
	struct GetPositionOfSpawner;
	struct GetRotationOfSpawner;
	struct NotifySpawnerOfDeath;
}

/**
 * The spawner component (10) of a spawner object (LOT 176), made from the registry as the client makes it. It owns the
 * spawner (its nodes, what it spawned and its timers); the zone manager indexes spawners by the object's ID and name.
 * Everything else reaches the spawner through the spawner game messages (SpawnerMessages.h) sent to the object.
 */
class SpawnerComponent : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::SPAWNER;

	SpawnerComponent(Entity* parent, const int32_t componentID);
	~SpawnerComponent() override;

	void SetSpawner(std::unique_ptr<Spawner> spawner);
	Spawner* GetSpawner() const { return m_Spawner.get(); }

	// The spawner's timers run with its object, once a frame
	void Run(float deltaTime) override;

private:
	bool MsgSpawnerActivate(GameMessages::SpawnerActivate& msg);
	bool MsgSpawnerDeactivate(GameMessages::SpawnerDeactivate& msg);
	bool MsgSpawnerReset(GameMessages::SpawnerReset& msg);
	bool MsgSpawnerDestroyObjects(GameMessages::SpawnerDestroyObjects& msg);
	bool MsgSpawnerIsActive(GameMessages::SpawnerIsActive& msg);
	bool MsgSpawnerGetTotalSpawned(GameMessages::SpawnerGetTotalSpawned& msg);
	bool MsgSpawnerGetCurrentSpawned(GameMessages::SpawnerGetCurrentSpawned& msg);
	bool MsgSpawnerGetNumToMaintain(GameMessages::SpawnerGetNumToMaintain& msg);
	bool MsgSpawnerGetNumNodes(GameMessages::SpawnerGetNumNodes& msg);
	bool MsgSpawnerSetNumToMaintain(GameMessages::SpawnerSetNumToMaintain& msg);
	bool MsgSpawnerSetMaxToSpawn(GameMessages::SpawnerSetMaxToSpawn& msg);
	bool MsgSpawnerGetMaxToSpawn(GameMessages::SpawnerGetMaxToSpawn& msg);
	bool MsgSpawnerGetRespawnTime(GameMessages::SpawnerGetRespawnTime& msg);
	bool MsgSpawnerSetRespawnTime(GameMessages::SpawnerSetRespawnTime& msg);
	bool MsgSpawnerGetAllObjectIDsSpawned(GameMessages::SpawnerGetAllObjectIDsSpawned& msg);
	bool MsgSpawnerSpawnNewAtIndex(GameMessages::SpawnerSpawnNewAtIndex& msg);
	bool MsgSpawnerSetSpawnTemplateID(GameMessages::SpawnerSetSpawnTemplateID& msg);
	bool MsgSpawnerGetSpawnTemplateID(GameMessages::SpawnerGetSpawnTemplateID& msg);
	bool MsgGetPositionOfSpawner(GameMessages::GetPositionOfSpawner& msg);
	bool MsgGetRotationOfSpawner(GameMessages::GetRotationOfSpawner& msg);
	bool MsgNotifySpawnerOfDeath(GameMessages::NotifySpawnerOfDeath& msg);

	std::unique_ptr<Spawner> m_Spawner;
};

#endif // SPAWNERCOMPONENT_H

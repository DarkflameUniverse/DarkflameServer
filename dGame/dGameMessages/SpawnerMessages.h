#ifndef SPAWNERMESSAGES_H
#define SPAWNERMESSAGES_H

#include "GameMessages.h"
#include "NiPoint3.h"

#include <vector>

// Game messages to and from spawner objects (LOT 176 with a SpawnerComponent). All are server only: they never go on
// the wire. Scripts find a spawner by name (dZoneManager::GetSpawnerIDsByName) and send these to its object. Fields
// marked "returned" are filled in by the handler.
namespace GameMessages {
	// Turns the spawner on and has it spawn what it maintains at once (or after its respawn time with bUseRespawnTime)
	struct SpawnerActivate : public GameMsg {
		SpawnerActivate() : GameMsg(MessageType::Game::SPAWNER_ACTIVATE) {}

		bool bSpawnerWasAlreadyActive{}; // returned
		bool bSpawnerNotOnSpawnTimer{}; // returned
		bool bUseRespawnTime{};
	};

	// Stops the spawner spawning more (what it spawned stays)
	struct SpawnerDeactivate : public GameMsg {
		SpawnerDeactivate() : GameMsg(MessageType::Game::SPAWNER_DEACTIVATE) {}
	};

	// Kills what the spawner spawned and starts it over
	struct SpawnerReset : public GameMsg {
		SpawnerReset() : GameMsg(MessageType::Game::SPAWNER_RESET) {}

		uint32_t bSpawnerResetCount{}; // returned: how many spawned objects there were
		bool bSpawnerNotOnSpawnTimer{}; // returned
		bool bUseRespawnTime{};
	};

	// Kills everything the spawner spawned
	struct SpawnerDestroyObjects : public GameMsg {
		SpawnerDestroyObjects() : GameMsg(MessageType::Game::SPAWNER_DESTROY_OBJECTS) {}

		bool bDieSilent{ true };
	};

	struct SpawnerIsActive : public GameMsg {
		SpawnerIsActive() : GameMsg(MessageType::Game::SPAWNER_IS_ACTIVE) {}

		bool bActive{}; // returned
	};

	// How many objects the spawner has spawned since it was made or last reset
	struct SpawnerGetTotalSpawned : public GameMsg {
		SpawnerGetTotalSpawned() : GameMsg(MessageType::Game::SPAWNER_GET_TOTAL_SPAWNED) {}

		int32_t iSpawned{}; // returned
	};

	// How many objects the spawner spawned are still there
	struct SpawnerGetCurrentSpawned : public GameMsg {
		SpawnerGetCurrentSpawned() : GameMsg(MessageType::Game::SPAWNER_GET_CURRENT_SPAWNED) {}

		int32_t iSpawned{}; // returned
	};

	struct SpawnerGetNumToMaintain : public GameMsg {
		SpawnerGetNumToMaintain() : GameMsg(MessageType::Game::SPAWNER_GET_NUM_TO_MAINTAIN) {}

		uint32_t uiNum{}; // returned
	};

	struct SpawnerGetNumNodes : public GameMsg {
		SpawnerGetNumNodes() : GameMsg(MessageType::Game::SPAWNER_GET_NUM_NODES) {}

		uint32_t uiNum{}; // returned
	};

	struct SpawnerSetNumToMaintain : public GameMsg {
		SpawnerSetNumToMaintain() : GameMsg(MessageType::Game::SPAWNER_SET_NUM_TO_MAINTAIN) {}

		uint32_t uiNum{};
	};

	// -1 spawns without limit
	struct SpawnerSetMaxToSpawn : public GameMsg {
		SpawnerSetMaxToSpawn() : GameMsg(MessageType::Game::SPAWNER_SET_MAX_TO_SPAWN) {}

		int32_t iNum{};
	};

	struct SpawnerGetMaxToSpawn : public GameMsg {
		SpawnerGetMaxToSpawn() : GameMsg(MessageType::Game::SPAWNER_GET_MAX_TO_SPAWN) {}

		int32_t iNum{}; // returned
	};

	// In seconds
	struct SpawnerGetRespawnTime : public GameMsg {
		SpawnerGetRespawnTime() : GameMsg(MessageType::Game::SPAWNER_GET_RESPAWN_TIME) {}

		float fTime{}; // returned
	};

	struct SpawnerSetRespawnTime : public GameMsg {
		SpawnerSetRespawnTime() : GameMsg(MessageType::Game::SPAWNER_SET_RESPAWN_TIME) {}

		float fTime{};
	};

	// The objects the spawner spawned that are still there
	struct SpawnerGetAllObjectIDsSpawned : public GameMsg {
		SpawnerGetAllObjectIDsSpawned() : GameMsg(MessageType::Game::SPAWNER_GET_ALL_OBJECT_IDS_SPAWNED) {}

		std::vector<LWOOBJID> objects{}; // returned
	};

	// A new object at the node of that index (in the network's node order), whatever the spawner's counts
	struct SpawnerSpawnNewAtIndex : public GameMsg {
		SpawnerSpawnNewAtIndex() : GameMsg(MessageType::Game::SPAWNER_SPAWN_NEW_AT_INDEX) {}

		int32_t spawnLocIndex{};
	};

	// What the spawner spawns from now on
	struct SpawnerSetSpawnTemplateID : public GameMsg {
		SpawnerSetSpawnTemplateID() : GameMsg(MessageType::Game::SPAWNER_SET_SPAWN_TEMPLATE_ID) {}

		LOT iObjTemplate{ LOT_NULL };
	};

	struct SpawnerGetSpawnTemplateID : public GameMsg {
		SpawnerGetSpawnTemplateID() : GameMsg(MessageType::Game::SPAWNER_GET_SPAWN_TEMPLATE_ID) {}

		LOT iObjTemplate{ LOT_NULL }; // returned
	};

	// The position of the spawner's node nodeID (the first node for -1)
	struct GetPositionOfSpawner : public GameMsg {
		GetPositionOfSpawner() : GameMsg(MessageType::Game::GET_POSITION_OF_SPAWNER) {}

		NiPoint3 pos{}; // returned
		int32_t nodeID{ -1 };
	};

	// The rotation of the spawner's node nodeID (the first node for -1)
	struct GetRotationOfSpawner : public GameMsg {
		GetRotationOfSpawner() : GameMsg(MessageType::Game::GET_ROTATION_OF_SPAWNER) {}

		float w{ 1.0f }; // returned
		float x{ 0.0f }; // returned
		float y{ 0.0f }; // returned
		float z{ 0.0f }; // returned
		int32_t nodeID{ -1 };
	};

	// An object the spawner spawned died (sent by that object to its spawner)
	struct NotifySpawnerOfDeath : public GameMsg {
		NotifySpawnerOfDeath() : GameMsg(MessageType::Game::NOTIFY_SPAWNER_OF_DEATH) {}

		LWOOBJID objectID{};
	};

	// An object the spawner spawned is loaded (sent to its spawner)
	struct SpawnedObjectLoaded : public GameMsg {
		SpawnedObjectLoaded() : GameMsg(MessageType::Game::SPAWNED_OBJECT_LOADED) {}

		LWOOBJID objectID{};
		LOT templateID{ LOT_NULL };
		int32_t spawnNode{ -1 }; // -1 when the spawner is not a network
	};

	// Asked of a spawned object: the spawner that made it and the index of its node
	struct GetSpawnedObjectSpawnerInfo : public GameMsg {
		GetSpawnedObjectSpawnerInfo() : GameMsg(MessageType::Game::GET_SPAWNED_OBJECT_SPAWNER_INFO) {}

		LWOOBJID spawnerID{ LWOOBJID_EMPTY }; // returned
		int32_t spawnerNodeIndex{ -1 }; // returned
	};
}

#endif // SPAWNERMESSAGES_H

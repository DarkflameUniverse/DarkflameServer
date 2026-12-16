#pragma once

#include <vector>

#include "dCommonVars.h"
#include "NiPoint3.h"
#include "NiQuaternion.h"
#include "LDFFormat.h"

class Spawner;

struct EntityInfo {
	EntityInfo() {
		spawner = nullptr;
		spawnerID = 0;
		hasSpawnerNodeID = false;
		spawnerNodeID = 0;
		id = 0;
		lot = LOT_NULL;
		pos = { 0,0,0 };
		rot = { 0,0,0,0 };
		settings = {};
		networkSettings = {};
		scale = 1.0f;
	}

	Spawner* spawner;
	LWOOBJID spawnerID;

	bool hasSpawnerNodeID;
	uint32_t spawnerNodeID;
	// The index of the spawner node it was spawned at (GetSpawnedObjectSpawnerInfo), -1 when none
	int32_t spawnerNodeIndex = -1;

	LWOOBJID id;
	LOT lot;
	NiPoint3 pos;
	NiQuaternion rot = QuatUtils::IDENTITY;
	LwoNameValue settings;
	LwoNameValue networkSettings;
	float scale;
	// The zone scene (its scene id) the object was placed in, for scene ghosting; -1: none (spawned at run time)
	int32_t scene = -1;
	// An object placed in a scene file and made by the server from it (no spawner): the client loads the same object,
	// with the same ID, from its own copy of the scene, so the server never constructs it
	bool sceneObject = false;
};

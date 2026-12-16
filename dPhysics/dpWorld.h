#pragma once

#include <cstdint>

class dNavMesh;
class dpEntity;

namespace dpWorld {
	void Initialize(uint32_t zoneID, bool generateNewNavMesh = true);
	void Shutdown();
	void Reload();

	bool ShouldUseSP(uint32_t zoneID);
	bool IsLoaded();

	void StepWorld(float deltaTime);

	void AddEntity(dpEntity* entity);
	void RemoveEntity(dpEntity* entity);

	dNavMesh* GetNavMesh();
	// Replaces the zone's navmesh, which the world then owns (used by tests)
	void SetNavMesh(dNavMesh* navMesh);

	// use_detour_crowd (default on): the zone's navmesh gets a crowd that server-moved objects walk in
	bool IsCrowdEnabled();
	// Steps the zone's crowd (in the world loop, before the entities update)
	void UpdateCrowd(float deltaTime);
};

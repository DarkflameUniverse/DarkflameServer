#pragma once

#include <cstdint>
#include <vector>

class NiPoint3;
class rcHeightfield;
class rcCompactHeightfield;
class rcContourSet;
class rcPolyMesh;
class rcPolyMeshDetail;
class InputGeom;
class dtNavMesh;
class dtNavMeshQuery;
class dtCrowd;
class rcContext;

// What a crowd agent is made with: its size from the object's physics, its speeds from its movement
struct dNavAgentParams {
	float radius = 0.5f;
	float height = 2.0f;
	float maxSpeed = 10.0f;
	float maxAcceleration = 80.0f;
};

class dNavMesh {
public:
	dNavMesh(uint32_t zoneId);
	// Takes a mesh built elsewhere (tests)
	explicit dNavMesh(dtNavMesh* mesh);
	~dNavMesh();

	// The zone's crowd: the objects moving on this navmesh avoid each other. Without a loaded navmesh there is none.
	static constexpr int32_t CROWD_MAX_AGENTS = 1024;
	static constexpr float CROWD_MAX_AGENT_RADIUS = 6.0f;
	bool InitCrowd(int32_t maxAgents = CROWD_MAX_AGENTS, float maxAgentRadius = CROWD_MAX_AGENT_RADIUS);
	bool HasCrowd() const { return m_Crowd != nullptr; }
	// Tells this crowd from earlier ones (0: none), so an agent index is never used in a crowd it is not in
	uint32_t GetCrowdId() const { return m_CrowdId; }
	// Moves every agent one step (the zone's update, before the objects read their agents)
	void UpdateCrowd(float deltaTime);
	int32_t GetCrowdAgentCount() const;

	// An agent at the nearest navmesh point (within 32 units), -1 when there is no crowd, no room or no navmesh there
	int32_t AddAgent(const NiPoint3& position, const dNavAgentParams& params);
	void RemoveAgent(int32_t agent);
	bool IsAgentActive(int32_t agent) const;
	void SetAgentParams(int32_t agent, const dNavAgentParams& params);
	// Walks the agent to the nearest navmesh point of the target; false when there is none
	bool SetAgentTarget(int32_t agent, const NiPoint3& target);
	// Walks the agent at this velocity (still avoiding the others), with no slowing down at the end
	bool SetAgentVelocity(int32_t agent, const NiPoint3& velocity);
	// The agent stands where it is
	void StopAgent(int32_t agent);
	// Puts the agent on the navmesh point nearest the position, standing; false when there is none
	bool TeleportAgent(int32_t agent, const NiPoint3& position);
	NiPoint3 GetAgentPosition(int32_t agent) const;
	NiPoint3 GetAgentVelocity(int32_t agent) const;

	/**
	 * Get the height at a point
	 *
	 * @param location The location to check for height at. This is the center of the search area.
	 * @param halfExtentsHeight The half extents height of the search area. This is the distance from the center to the top and bottom of the search area.
	 * The larger the value of halfExtentsHeight is, the larger the performance cost of the query.
	 * @return float The height at the point. If the point is not on the navmesh, the height of the point is returned.
	 */
	float GetHeightAtPoint(const NiPoint3& location, const float halfExtentsHeight = 32.0f) const;
	std::vector<NiPoint3> GetPath(const NiPoint3& startPos, const NiPoint3& endPos, float speed = 10.0f);
	NiPoint3 NearestPoint(const NiPoint3& location, const float halfExtent = 32.0f) const;
	bool IsNavmeshLoaded() const { return m_NavMesh != nullptr; }

private:
	void LoadNavmesh();

	uint32_t m_ZoneId;

	dtNavMesh* m_NavMesh = nullptr;
	dtNavMeshQuery* m_NavQuery = nullptr;
	dtCrowd* m_Crowd = nullptr;
	float m_CrowdMaxRadius = CROWD_MAX_AGENT_RADIUS;
	uint32_t m_CrowdId = 0;
	uint8_t m_NavMeshDrawFlags;
};

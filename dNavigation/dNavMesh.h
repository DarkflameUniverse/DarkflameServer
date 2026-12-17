#pragma once

#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "NiPoint3.h"
#include "dNavFootprints.h"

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
class dtTileCache;
struct dtTileCacheParams;

namespace dNavTileCache {
	struct FastLzCompressor;
	struct LinearAllocator;
	struct MeshProcess;
}

// What a crowd agent is made with: its size from the object's physics, its speeds from its movement
struct dNavAgentParams {
	float radius = 0.5f;
	float height = 2.0f;
	float maxSpeed = 10.0f;
	float maxAcceleration = 80.0f;
};

// A navmesh polygon (a Detour dtPolyRef)
using dNavPolyRef = uint64_t;

/**
 * Polygon flags. Every polygon of a shipped navmesh has WALK only; the others are set while the server runs, and the
 * server's paths and crowd leave out the polygons that have one of them (EXCLUDED).
 */
namespace dNavPolyFlags {
	constexpr uint16_t WALK = 0x01;
	// A solid object stands there: a closed door or gate, a built quick build wall
	constexpr uint16_t BLOCKED = 0x02;
	// The polygon is on top of an object that isn't there now: a quick build bridge not built, a platform moved away
	constexpr uint16_t UNSUPPORTED = 0x04;
	constexpr uint16_t EXCLUDED = BLOCKED | UNSUPPORTED;
};

// An upright shape an object stands in, in the world: a box turned about the vertical axis, or a cylinder
struct dNavFootprint {
	enum class eShape : uint8_t { BOX, CYLINDER };
	eShape shape = eShape::BOX;
	// A box's center, a cylinder's bottom center
	NiPoint3 center{};
	// A box's half size along its own axes (x across, y up, z along)
	NiPoint3 halfExtents{};
	// A box's turn about the vertical axis, in radians: its x axis is (cos yaw, 0, -sin yaw)
	float yaw = 0.0f;
	float radius = 0.0f;
	float height = 0.0f;
};

// The polygons an object's shape changes
struct dNavFootprintPolys {
	// Ground the object stands on or in, too high to step over and too low to walk under: closed while it is solid
	std::vector<dNavPolyRef> blocked;
	// Walked on on top of the object (wholly inside it, above the ground it stands on): open only while it is there
	std::vector<dNavPolyRef> surface;
};

class dNavMesh {
public:
	// Whether a zone's tile cache set (<zone>.tcbin) is loaded in place of its plain navmesh (<zone>.bin)
	enum class eTileCacheMode : uint8_t {
		// When the set is there (navmesh_obstacles 1, the default)
		WHEN_PRESENT,
		// Never: always the plain navmesh, with no obstacles (navmesh_obstacles 0)
		OFF,
	};

	// The zone's navmesh from the server's navmeshes folder
	explicit dNavMesh(uint32_t zoneId, eTileCacheMode mode = eTileCacheMode::WHEN_PRESENT);
	// The zone's navmesh from this folder
	dNavMesh(uint32_t zoneId, const std::filesystem::path& directory, eTileCacheMode mode);
	// Takes a mesh built elsewhere (tests)
	explicit dNavMesh(dtNavMesh* mesh);
	// Reads a navmesh file; nullptr when it is missing or broken
	static dtNavMesh* ReadFile(const std::string& path);
	~dNavMesh();

	// The zone's crowd: the objects moving on this navmesh avoid each other. Without a loaded navmesh there is none.
	static constexpr int32_t CROWD_MAX_AGENTS = 1024;
	static constexpr float CROWD_MAX_AGENT_RADIUS = 6.0f;
	bool InitCrowd(int32_t maxAgents = CROWD_MAX_AGENTS, float maxAgentRadius = CROWD_MAX_AGENT_RADIUS);
	bool HasCrowd() const { return m_Crowd != nullptr; }
	// Tells this crowd from earlier ones (0: none), so an agent index is never used in a crowd it is not in
	uint32_t GetCrowdId() const { return m_CrowdId; }
	// Rebuilds the tiles queued obstacle changes touch (UpdateTileCache), then moves every agent one step (the zone's
	// update, before the objects read their agents)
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
	// The height of the walkable ground straight under or over the point (the surface nearest it within
	// halfExtentsHeight); nothing when no navmesh polygon lies there
	std::optional<float> GetGroundHeight(const NiPoint3& location, float halfExtentsHeight) const;
	std::vector<NiPoint3> GetPath(const NiPoint3& startPos, const NiPoint3& endPos, float speed = 10.0f);
	NiPoint3 NearestPoint(const NiPoint3& location, const float halfExtent = 32.0f) const;
	bool IsNavmeshLoaded() const { return m_NavMesh != nullptr; }
	// Tells this navmesh from earlier ones, so polygons found on one are never changed on another
	uint32_t GetId() const { return m_Id; }

	/**
	 * The polygons an object standing in these shapes changes. A polygon is under the object when its middle is inside
	 * a shape grown by the agent radius the mesh was made for. It is blocked when it lies about the object's base (no
	 * higher than a step above it), the object stands higher than a step over it, and no walker fits under the object;
	 * it is the object's surface when it lies higher than a step above the base and no higher than a step above the
	 * top, wholly inside the grown shape.
	 */
	dNavFootprintPolys FindFootprintPolys(std::span<const dNavFootprint> shapes) const;

	/**
	 * Polygon uses, counted per polygon so objects that share one don't undo each other:
	 * - a blocker closes the polygon (BLOCKED);
	 * - a surface is a polygon some object holds up: closed (UNSUPPORTED) unless one of them supports it now.
	 */
	void AddPolyBlocker(std::span<const dNavPolyRef> polys);
	void RemovePolyBlocker(std::span<const dNavPolyRef> polys);
	void AddPolySurface(std::span<const dNavPolyRef> polys);
	void RemovePolySurface(std::span<const dNavPolyRef> polys);
	void AddPolySupport(std::span<const dNavPolyRef> polys);
	void RemovePolySupport(std::span<const dNavPolyRef> polys);
	// The polygon's flags, 0 when it isn't one
	uint16_t GetPolyFlags(dNavPolyRef poly) const;
	// Whether the server's paths and crowd may use the polygon
	bool IsPolyOpen(dNavPolyRef poly) const;
	// The polygon nearest the point (within the paths' reach), open or not; 0 when there is none
	dNavPolyRef FindPoly(const NiPoint3& location, float halfExtent = 32.0f) const;

	/**
	 * Obstacles: with a tile cache set loaded, an object that comes and goes (a smashable, a
	 * blocker spawned at run time) cuts its shapes out of the navmesh while it stands, so the paths and the crowd go
	 * round it. Each shape is grown by the agent radius the layers were eroded with, and lowered by the climb height so
	 * it reaches the floor it stands on. The tiles are rebuilt a few at a time in UpdateCrowd.
	 */
	bool HasTileCache() const { return m_TileCache != nullptr; }
	const dtTileCacheParams* GetTileCacheParams() const;
	// Cuts these shapes out until RemoveObstacle; 0 (nothing) without a tile cache or shapes. Handles are never reused.
	uint32_t AddObstacle(std::span<const dNavFootprint> shapes);
	// Puts the area back (0 and unknown handles do nothing)
	void RemoveObstacle(uint32_t handle);
	// Obstacles added and not removed
	size_t GetObstacleCount() const { return m_Obstacles.size(); }
	// Tile cache obstacles the obstacles are made of (big ones are split so each touches few enough tiles)
	size_t GetObstaclePieceCount(uint32_t handle) const;

	// Tile rebuilds per UpdateCrowd (one is about a millisecond in a debug build)
	static constexpr int32_t TILE_BUILDS_PER_UPDATE = 8;
	// Hands queued obstacle changes to the tile cache and rebuilds up to maxTileBuilds tiles; true when all are done
	bool UpdateTileCache(int32_t maxTileBuilds = TILE_BUILDS_PER_UPDATE);
	// Does every queued obstacle change now (load, tests)
	void FlushTileCache();
	// Tile rebuilds that failed (logged), each leaving its tile as it was
	int32_t GetFailedTileRebuilds() const { return m_FailedTileRebuilds; }

	// How long loading took and the tile cache's size (logged on load)
	struct LoadStats {
		double seconds = 0.0;
		int32_t layers = 0;
		size_t compressedBytes = 0;
	};
	const LoadStats& GetLoadStats() const { return m_LoadStats; }

private:
	void LoadNavmesh(const std::filesystem::path& directory, eTileCacheMode mode);
	bool LoadTileCache(const std::filesystem::path& path);
	void InitQuery();

	struct PolyUseCounts {
		uint16_t blockers = 0;
		uint16_t surfaces = 0;
		uint16_t supports = 0;
		bool Empty() const { return blockers == 0 && surfaces == 0 && supports == 0; }
	};
	struct PolyUse {
		uint16_t baseFlags = 0;
		// The uses by the polygon they were made on: a polygon a tile rebuild split or merged keeps each user's once
		std::unordered_map<dNavPolyRef, PolyUseCounts> origins;
		// The polygon's outline and middle, to find the ones that replace it when a tile cache rebuild changes its tile
		float verts[6 * 3]{};
		uint8_t vertCount = 0;
		float middle[3]{};
		// Its tile was rebuilt and nothing is there now (an obstacle covers it): no flags until a polygon is back
		bool lost = false;
	};
	enum class eUse : uint8_t { BLOCKER, SURFACE, SUPPORT };
	void ChangePolyUse(std::span<const dNavPolyRef> polys, eUse use, bool add);
	void ApplyPolyUse(dNavPolyRef ref, const PolyUse& polyUse);
	// The polygons that took over a replaced one's use (the ref itself when none did)
	void ResolvePolyRef(dNavPolyRef ref, std::vector<dNavPolyRef>& out, int32_t depth = 0) const;
	bool ReadPolyOutline(dNavPolyRef ref, PolyUse& polyUse) const;
	// After tile rebuilds: the uses of replaced polygons move to the polygons now in their place
	void RemapPolyUses();
	std::unordered_map<dNavPolyRef, std::vector<dNavPolyRef>> m_PolyAliases;

	uint32_t m_Id = 0;
	std::unordered_map<dNavPolyRef, PolyUse> m_PolyUses;

	struct ObstaclePiece {
		dNavObstacleShape shape;
		uint32_t ref = 0; // the tile cache's obstacle ref once handed to it
		int32_t touched = 0; // tiles (layers) it touches
	};
	struct PendingRemove {
		uint32_t ref = 0;
		int32_t touched = 0;
	};
	// Splits a shape until each piece touches at most DT_MAX_TOUCHED_TILES layers
	void SplitObstacle(const dNavObstacleShape& shape, int32_t depth, std::vector<ObstaclePiece>& out) const;
	int32_t CountTouchedTiles(const dNavObstacleShape& shape, int32_t* columns = nullptr) const;
	// Hands the tile cache as many queued changes as it can take in one go; false when there were none
	bool SubmitObstacleBatch();

	uint32_t m_ZoneId;

	dtNavMesh* m_NavMesh = nullptr;
	dtNavMeshQuery* m_NavQuery = nullptr;
	dtCrowd* m_Crowd = nullptr;
	float m_CrowdMaxRadius = CROWD_MAX_AGENT_RADIUS;
	uint32_t m_CrowdId = 0;
	uint8_t m_NavMeshDrawFlags;

	dtTileCache* m_TileCache = nullptr;
	std::unique_ptr<dNavTileCache::FastLzCompressor> m_TileCacheCompressor;
	std::unique_ptr<dNavTileCache::LinearAllocator> m_TileCacheAllocator;
	std::unique_ptr<dNavTileCache::MeshProcess> m_TileCacheMeshProcess;
	LoadStats m_LoadStats;

	std::unordered_map<uint32_t, std::vector<ObstaclePiece>> m_Obstacles;
	// Pieces not yet handed to the tile cache (handle, piece index), and obstacles to take out of it
	std::deque<std::pair<uint32_t, uint32_t>> m_PendingAdds;
	std::deque<PendingRemove> m_PendingRemoves;
	// A batch is with the tile cache and not all its tiles are rebuilt
	bool m_TileCacheBusy = false;
	int32_t m_FailedTileRebuilds = 0;
};

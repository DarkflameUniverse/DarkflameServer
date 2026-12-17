#include "dNavMesh.h"


#include "Game.h"
#include "Logger.h"
#include "dPlatforms.h"
#include "NiPoint3.h"
#include "BinaryIO.h"
#include "BinaryPathFinder.h"

#include "dZoneManager.h"
#include "DluAssert.h"
#include "DetourExtensions.h"
#include "ZoneFileLog.h"
#include "DetourCrowd.h"
#include "dNavTileCache.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>

namespace {
	// The scratch memory a tile cache tile is built in
	constexpr size_t TILE_BUILD_MEMORY = 1024 * 1024;
	// How far from the navmesh a point may be to still find it (the paths use the same)
	constexpr float NAVMESH_SEARCH_EXTENT = 32.0f;
	// How strongly agents keep apart
	constexpr float CROWD_SEPARATION_WEIGHT = 2.0f;
	// Turns stay sharp corners (no ANTICIPATE_TURNS), as the object's movement always was
	constexpr unsigned char CROWD_UPDATE_FLAGS = DT_CROWD_OBSTACLE_AVOIDANCE | DT_CROWD_SEPARATION | DT_CROWD_OPTIMIZE_VIS | DT_CROWD_OPTIMIZE_TOPO;

	// The filter of every path, height and crowd query: polygons a door, gate or missing quick build closes are left out
	dtQueryFilter PathFilter() {
		dtQueryFilter filter{};
		filter.setExcludeFlags(dNavPolyFlags::EXCLUDED);
		return filter;
	}

	uint32_t NextNavMeshId() {
		static uint32_t lastId = 0;
		return ++lastId;
	}

	dtCrowdAgentParams ToCrowdParams(const dNavAgentParams& params, const float maxRadius) {
		dtCrowdAgentParams out{};
		out.radius = std::clamp(params.radius, 0.1f, maxRadius);
		out.height = std::max(params.height, 0.1f);
		out.maxSpeed = std::max(params.maxSpeed, 0.0f);
		out.maxAcceleration = std::max(params.maxAcceleration, 0.0f);
		out.collisionQueryRange = out.radius * 12.0f;
		out.pathOptimizationRange = out.radius * 30.0f;
		out.updateFlags = CROWD_UPDATE_FLAGS;
		out.obstacleAvoidanceType = 0;
		out.queryFilterType = 0;
		out.separationWeight = CROWD_SEPARATION_WEIGHT;
		return out;
	}
}

dNavMesh::dNavMesh(const uint32_t zoneId, const eTileCacheMode mode)
	: dNavMesh(zoneId, BinaryPathFinder::GetBinaryDir() / "navmeshes", mode) {
}

dNavMesh::dNavMesh(const uint32_t zoneId, const std::filesystem::path& directory, const eTileCacheMode mode) {
	m_ZoneId = zoneId;

	this->LoadNavmesh(directory, mode);

	if (m_NavMesh) {
		InitQuery();
		LOG("Navmesh loaded successfully!");
	} else {
		LOG("Navmesh loading failed (This may be intended).");
	}
}

dNavMesh::dNavMesh(dtNavMesh* mesh) {
	m_ZoneId = 0;
	m_NavMesh = mesh;
	if (m_NavMesh) InitQuery();
}

void dNavMesh::InitQuery() {
	m_Id = NextNavMeshId();
	m_NavQuery = dtAllocNavMeshQuery();
	m_NavQuery->init(m_NavMesh, 2048);
}

dNavMesh::~dNavMesh() {
	// Clean up Recast information

	// The crowd uses the mesh: it goes first; the tile cache builds into the mesh: it goes before it
	if (m_Crowd) dtFreeCrowd(m_Crowd);
	if (m_TileCache) dtFreeTileCache(m_TileCache);
	if (m_NavMesh) dtFreeNavMesh(m_NavMesh);
	if (m_NavQuery) dtFreeNavMeshQuery(m_NavQuery);
}

void dNavMesh::LoadNavmesh(const std::filesystem::path& directory, const eTileCacheMode mode) {
	// The tile cache set next to the plain navmesh, when there is one
	if (mode == eTileCacheMode::WHEN_PRESENT) {
		const auto tileCachePath = directory / (std::to_string(m_ZoneId) + ".tcbin");
		if (BinaryIO::DoesFileExist(tileCachePath.string())) {
			if (LoadTileCache(tileCachePath)) return;
			LOG("Couldn't load the navmesh tile cache %s, using the plain navmesh", tileCachePath.string().c_str());
		}
	}

	std::string path = (directory / (std::to_string(m_ZoneId) + ".bin")).string();

	if (!BinaryIO::DoesFileExist(path)) {
		return;
	}

	// Master watches the files a world loaded (docs/WorldHotReload.md); a broken one too, so fixing it reloads the world
	ZoneFileLog::RecordFile(ZoneFileLog::eKind::NAVMESH, path);
	m_NavMesh = ReadFile(path);
}

dtNavMesh* dNavMesh::ReadFile(const std::string& path) {
	struct FPClose {
		FILE* fp{};
		~FPClose() { if (fp) fclose(fp); }
	} fp;

#ifdef _WIN32
	fopen_s(&fp.fp, path.c_str(), "rb");
#elif __APPLE__
	// macOS has 64bit file IO by default
	fp.fp = fopen(path.c_str(), "rb");
#else
	fp.fp = fopen64(path.c_str(), "rb");
#endif

	if (!fp.fp) {
		return nullptr;
	}
	// Read header.
	NavMeshSetHeader header;
	size_t readLen = fread(&header, sizeof(NavMeshSetHeader), 1, fp.fp);
	if (readLen != 1) {
		return nullptr;
	}

	if (header.magic != NAVMESHSET_MAGIC) {
		return nullptr;
	}

	if (header.version != NAVMESHSET_VERSION) {
		return nullptr;
	}

	dtNavMesh* mesh = dtAllocNavMesh();
	if (!mesh) {
		return nullptr;
	}

	dtStatus status = mesh->init(&header.params);
	if (dtStatusFailed(status)) {
		dtFreeNavMesh(mesh);
		return nullptr;
	}

	// Read tiles.
	for (int i = 0; i < header.numTiles; ++i) {
		NavMeshTileHeader tileHeader;
		readLen = fread(&tileHeader, sizeof(tileHeader), 1, fp.fp);
		if (readLen != 1) {
			dtFreeNavMesh(mesh);
			return nullptr;
		}

		if (!tileHeader.tileRef || !tileHeader.dataSize)
			break;

		unsigned char* data = static_cast<unsigned char*>(dtAlloc(tileHeader.dataSize, DT_ALLOC_PERM));
		if (!data) break;
		memset(data, 0, tileHeader.dataSize);
		readLen = fread(data, tileHeader.dataSize, 1, fp.fp);
		if (readLen != 1) {
			dtFree(data);
			dtFreeNavMesh(mesh);
			return nullptr;
		}

		mesh->addTile(data, tileHeader.dataSize, DT_TILE_FREE_DATA, tileHeader.tileRef, 0);
	}

	return mesh;
}

std::optional<float> dNavMesh::GetGroundHeight(const NiPoint3& location, const float halfExtentsHeight) const {
	if (!m_NavMesh || !m_NavQuery) return std::nullopt;

	const float pos[3] = { location.x, location.y, location.z };
	// A narrow column: only polygons over or under the point itself
	const float extents[3] = { 0.5f, halfExtentsHeight, 0.5f };
	const auto filter = PathFilter();
	dtPolyRef ref = 0;
	float nearest[3]{};
	if (dtStatusFailed(m_NavQuery->findNearestPoly(pos, extents, &filter, &ref, nearest)) || ref == 0) return std::nullopt;
	float height = 0.0f;
	if (dtStatusFailed(m_NavQuery->getPolyHeight(ref, pos, &height))) return std::nullopt;
	return height;
}

bool dNavMesh::LoadTileCache(const std::filesystem::path& path) {
	const auto start = std::chrono::steady_clock::now();
	std::ifstream file(path, std::ios::binary);
	if (!file) return false;
	// Master watches the files a world loaded (docs/WorldHotReload.md); a broken one too, so fixing it reloads the world
	ZoneFileLog::RecordFile(ZoneFileLog::eKind::NAVMESH, path.string());

	dNavTileCache::SetHeader header{};
	if (!file.read(reinterpret_cast<char*>(&header), sizeof(header))) return false;
	if (header.magic != dNavTileCache::SET_MAGIC || header.version != dNavTileCache::SET_VERSION || header.numTiles < 0) return false;

	dtNavMesh* mesh = dtAllocNavMesh();
	if (!mesh) return false;
	if (dtStatusFailed(mesh->init(&header.meshParams))) {
		dtFreeNavMesh(mesh);
		return false;
	}

	auto compressor = std::make_unique<dNavTileCache::FastLzCompressor>();
	// Enough for any layer of a tile; a build that needs more fails (and logs)
	auto allocator = std::make_unique<dNavTileCache::LinearAllocator>(TILE_BUILD_MEMORY);
	auto meshProcess = std::make_unique<dNavTileCache::MeshProcess>();
	dtTileCache* cache = dtAllocTileCache();
	if (!cache || dtStatusFailed(cache->init(&header.cacheParams, allocator.get(), compressor.get(), meshProcess.get()))) {
		if (cache) dtFreeTileCache(cache);
		dtFreeNavMesh(mesh);
		return false;
	}

	// Every layer first, then every tile built from them
	LoadStats stats;
	std::vector<dtCompressedTileRef> tiles;
	tiles.reserve(header.numTiles);
	for (int32_t i = 0; i < header.numTiles; ++i) {
		dNavTileCache::TileHeader tileHeader{};
		if (!file.read(reinterpret_cast<char*>(&tileHeader), sizeof(tileHeader))) break;
		if (!tileHeader.tileRef || tileHeader.dataSize <= 0) break;

		auto* const data = static_cast<unsigned char*>(dtAlloc(tileHeader.dataSize, DT_ALLOC_PERM));
		if (!data) break;
		if (!file.read(reinterpret_cast<char*>(data), tileHeader.dataSize)) {
			dtFree(data);
			break;
		}

		dtCompressedTileRef tile = 0;
		if (dtStatusFailed(cache->addTile(data, tileHeader.dataSize, DT_COMPRESSEDTILE_FREE_DATA, &tile))) {
			dtFree(data);
			continue;
		}
		tiles.push_back(tile);
		stats.compressedBytes += tileHeader.dataSize;
	}

	int32_t failed = 0;
	for (const auto tile : tiles) {
		if (dtStatusFailed(cache->buildNavMeshTile(tile, mesh))) failed++;
	}
	if (failed) LOG("%i of %i navmesh tile cache layers of zone %u didn't build", failed, static_cast<int32_t>(tiles.size()), m_ZoneId);

	m_NavMesh = mesh;
	m_TileCache = cache;
	m_TileCacheCompressor = std::move(compressor);
	m_TileCacheAllocator = std::move(allocator);
	m_TileCacheMeshProcess = std::move(meshProcess);
	stats.layers = static_cast<int32_t>(tiles.size());
	stats.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	m_LoadStats = stats;
	LOG("Loaded the navmesh tile cache %s: %i layers (%zu KiB compressed) in %.2f s", path.string().c_str(), stats.layers, stats.compressedBytes / 1024, stats.seconds);
	return true;
}

const dtTileCacheParams* dNavMesh::GetTileCacheParams() const {
	return m_TileCache ? m_TileCache->getParams() : nullptr;
}

namespace {
	void ObstacleBounds(const dNavObstacleShape& shape, float* bmin, float* bmax) {
		// As the tile cache bounds them (dtTileCache::getObstacleBounds)
		if (shape.kind == dNavObstacleShape::eKind::CYLINDER) {
			bmin[0] = shape.center.x - shape.radius;
			bmin[1] = shape.center.y;
			bmin[2] = shape.center.z - shape.radius;
			bmax[0] = shape.center.x + shape.radius;
			bmax[1] = shape.center.y + shape.height;
			bmax[2] = shape.center.z + shape.radius;
			return;
		}
		const float maxr = 1.41f * std::max(shape.halfExtents.x, shape.halfExtents.z);
		bmin[0] = shape.center.x - maxr;
		bmin[1] = shape.center.y - shape.halfExtents.y;
		bmin[2] = shape.center.z - maxr;
		bmax[0] = shape.center.x + maxr;
		bmax[1] = shape.center.y + shape.halfExtents.y;
		bmax[2] = shape.center.z + maxr;
	}

	// Pieces deeper than this are kept as they are (each split halves a side)
	constexpr int32_t MAX_SPLIT_DEPTH = 12;
}

int32_t dNavMesh::CountTouchedTiles(const dNavObstacleShape& shape, int32_t* columns) const {
	float bmin[3];
	float bmax[3];
	ObstacleBounds(shape, bmin, bmax);
	const auto* const params = m_TileCache->getParams();
	const float tileWidth = params->width * params->cs;
	const float tileHeight = params->height * params->cs;
	if (columns) {
		const auto tx0 = static_cast<int32_t>(std::floor((bmin[0] - params->orig[0]) / tileWidth));
		const auto tx1 = static_cast<int32_t>(std::floor((bmax[0] - params->orig[0]) / tileWidth));
		const auto tz0 = static_cast<int32_t>(std::floor((bmin[2] - params->orig[2]) / tileHeight));
		const auto tz1 = static_cast<int32_t>(std::floor((bmax[2] - params->orig[2]) / tileHeight));
		*columns = (tx1 - tx0 + 1) * (tz1 - tz0 + 1);
	}
	constexpr int32_t MAX_COUNTED = 512;
	dtCompressedTileRef results[MAX_COUNTED];
	int count = 0;
	m_TileCache->queryTiles(bmin, bmax, results, &count, MAX_COUNTED);
	return count;
}

void dNavMesh::SplitObstacle(const dNavObstacleShape& shape, const int32_t depth, std::vector<ObstaclePiece>& out) const {
	int32_t columns = 0;
	const auto touched = CountTouchedTiles(shape, &columns);
	if (touched == 0) return; // over no walkable layer: nothing to cut
	if (touched <= DT_MAX_TOUCHED_TILES || depth >= MAX_SPLIT_DEPTH) {
		if (touched > DT_MAX_TOUCHED_TILES) LOG("A navmesh obstacle at %f %f %f touches %i layers; only %i are cut", shape.center.x, shape.center.y, shape.center.z, touched, DT_MAX_TOUCHED_TILES);
		out.push_back(ObstaclePiece{ shape, 0, std::min(touched, DT_MAX_TOUCHED_TILES) });
		return;
	}

	// Over more than one tile column: halved across; in one column: halved in height, so fewer layers overlap each half.
	// A cylinder halved across becomes the box round it.
	auto box = shape;
	if (shape.kind == dNavObstacleShape::eKind::CYLINDER) {
		if (columns <= 1) {
			const float half = shape.height * 0.5f;
			SplitObstacle(dNavObstacleShape::Cylinder(shape.center, shape.radius, half), depth + 1, out);
			SplitObstacle(dNavObstacleShape::Cylinder(shape.center + NiPoint3{ 0.0f, half, 0.0f }, shape.radius, half), depth + 1, out);
			return;
		}
		const float halfHeight = shape.height * 0.5f;
		box = dNavObstacleShape::Box(shape.center + NiPoint3{ 0.0f, halfHeight, 0.0f }, NiPoint3{ shape.radius, halfHeight, shape.radius }, 0.0f);
	}

	auto first = box;
	auto second = box;
	if (columns <= 1) {
		first.halfExtents.y = second.halfExtents.y = box.halfExtents.y * 0.5f;
		first.center.y -= first.halfExtents.y;
		second.center.y += second.halfExtents.y;
	} else {
		// Along the box's longer side: its own x axis is (cos yaw, 0, -sin yaw), its z axis (sin yaw, 0, cos yaw)
		const float cosYaw = std::cos(box.yaw);
		const float sinYaw = std::sin(box.yaw);
		NiPoint3 offset;
		if (box.halfExtents.x >= box.halfExtents.z) {
			first.halfExtents.x = second.halfExtents.x = box.halfExtents.x * 0.5f;
			offset = NiPoint3{ cosYaw, 0.0f, -sinYaw } * first.halfExtents.x;
		} else {
			first.halfExtents.z = second.halfExtents.z = box.halfExtents.z * 0.5f;
			offset = NiPoint3{ sinYaw, 0.0f, cosYaw } * first.halfExtents.z;
		}
		first.center = box.center - offset;
		second.center = box.center + offset;
	}
	SplitObstacle(first, depth + 1, out);
	SplitObstacle(second, depth + 1, out);
}

uint32_t dNavMesh::AddObstacle(const std::span<const dNavFootprint> footprints) {
	if (!m_TileCache || footprints.empty()) return 0;
	static uint32_t lastHandle = 0;

	// The layers were eroded by the agent radius when baked, obstacles are not: grown by it here. Lowered by the climb
	// height, so an object standing a little above its floor still cuts it.
	const auto* const params = m_TileCache->getParams();
	const float grow = params->walkableRadius;
	const float lower = params->walkableClimb;
	std::vector<ObstaclePiece> pieces;
	for (const auto& footprint : footprints) {
		auto shape = footprint.shape == dNavFootprint::eShape::CYLINDER
			? dNavObstacleShape::Cylinder(footprint.center, footprint.radius, footprint.height)
			: dNavObstacleShape::Box(footprint.center, footprint.halfExtents, footprint.yaw);
		if (shape.kind == dNavObstacleShape::eKind::CYLINDER) {
			if (shape.radius <= 0.0f) continue;
			shape.radius += grow;
			shape.center.y -= lower;
			shape.height = std::max(shape.height, 0.0f) + lower;
		} else {
			if (shape.halfExtents.x <= 0.0f && shape.halfExtents.z <= 0.0f) continue;
			shape.halfExtents.x = std::max(shape.halfExtents.x, 0.0f) + grow;
			shape.halfExtents.z = std::max(shape.halfExtents.z, 0.0f) + grow;
			const float halfHeight = std::max(shape.halfExtents.y, 0.0f) + lower * 0.5f;
			shape.center.y -= lower * 0.5f;
			shape.halfExtents.y = halfHeight;
		}
		SplitObstacle(shape, 0, pieces);
	}
	if (pieces.empty()) return 0;

	const uint32_t handle = ++lastHandle;
	for (uint32_t i = 0; i < pieces.size(); i++) m_PendingAdds.emplace_back(handle, i);
	m_Obstacles.emplace(handle, std::move(pieces));
	return handle;
}

void dNavMesh::RemoveObstacle(const uint32_t handle) {
	const auto it = m_Obstacles.find(handle);
	if (it == m_Obstacles.end()) return;
	for (const auto& piece : it->second) {
		if (piece.ref) m_PendingRemoves.push_back(PendingRemove{ piece.ref, piece.touched });
	}
	// Pieces never handed over need nothing undone
	std::erase_if(m_PendingAdds, [handle](const auto& pending) { return pending.first == handle; });
	m_Obstacles.erase(it);
}

size_t dNavMesh::GetObstaclePieceCount(const uint32_t handle) const {
	const auto it = m_Obstacles.find(handle);
	return it == m_Obstacles.end() ? 0 : it->second.size();
}

bool dNavMesh::SubmitObstacleBatch() {
	// The tile cache takes MAX_REQUESTS (64) changes at a time and rebuilds at most 64 tiles for them: a change whose
	// tiles don't fit is left without its rebuild, so a batch stops before that
	constexpr int32_t MAX_BATCH_REQUESTS = 64;
	constexpr int32_t MAX_BATCH_TILES = 64;
	int32_t requests = 0;
	int32_t tiles = 0;
	while (!m_PendingRemoves.empty() && requests < MAX_BATCH_REQUESTS) {
		const auto& pending = m_PendingRemoves.front();
		if (requests > 0 && tiles + pending.touched > MAX_BATCH_TILES) break;
		if (dtStatusFailed(m_TileCache->removeObstacle(pending.ref))) break;
		tiles += pending.touched;
		requests++;
		m_PendingRemoves.pop_front();
	}
	while (!m_PendingAdds.empty() && requests < MAX_BATCH_REQUESTS) {
		const auto [handle, index] = m_PendingAdds.front();
		auto& piece = m_Obstacles.at(handle).at(index);
		if (requests > 0 && tiles + piece.touched > MAX_BATCH_TILES) break;
		dtObstacleRef ref = 0;
		dtStatus status;
		if (piece.shape.kind == dNavObstacleShape::eKind::CYLINDER) {
			const float pos[3] = { piece.shape.center.x, piece.shape.center.y, piece.shape.center.z };
			status = m_TileCache->addObstacle(pos, piece.shape.radius, piece.shape.height, &ref);
		} else {
			const float center[3] = { piece.shape.center.x, piece.shape.center.y, piece.shape.center.z };
			const float half[3] = { piece.shape.halfExtents.x, piece.shape.halfExtents.y, piece.shape.halfExtents.z };
			status = m_TileCache->addBoxObstacle(center, half, piece.shape.yaw, &ref);
		}
		if (dtStatusDetail(status, DT_BUFFER_TOO_SMALL)) break;
		m_PendingAdds.pop_front();
		if (dtStatusFailed(status)) {
			static bool warned = false;
			if (!warned) LOG("The navmesh tile cache has no room for more obstacles (max %i)", m_TileCache->getParams()->maxObstacles);
			warned = true;
			continue;
		}
		piece.ref = ref;
		tiles += piece.touched;
		requests++;
	}
	return requests > 0;
}

bool dNavMesh::UpdateTileCache(const int32_t maxTileBuilds) {
	if (!m_TileCache) return true;
	for (int32_t builds = 0; builds < maxTileBuilds; builds++) {
		if (!m_TileCacheBusy) {
			if (!SubmitObstacleBatch()) return true;
			m_TileCacheBusy = true;
		}
		bool upToDate = false;
		// Takes the batch on its first call, then rebuilds one tile a call
		const auto status = m_TileCache->update(0.0f, m_NavMesh, &upToDate);
		// A tile that fails to rebuild (a layer cut into more regions than the builder takes) keeps its old polygons
		if (dtStatusFailed(status)) {
			m_FailedTileRebuilds++;
			LOG("A navmesh tile of zone %u failed to rebuild for its obstacles (status 0x%08x), its old polygons are kept", m_ZoneId, status);
		}
		if (upToDate) {
			m_TileCacheBusy = false;
			// Rebuilt tiles have new polygons with the plain flags: the doors, gates and quick builds on them close them again
			RemapPolyUses();
		}
	}
	return !m_TileCacheBusy && m_PendingAdds.empty() && m_PendingRemoves.empty();
}

void dNavMesh::FlushTileCache() {
	while (!UpdateTileCache(std::numeric_limits<int32_t>::max())) {}
}

NiPoint3 dNavMesh::NearestPoint(const NiPoint3& location, const float halfExtent) const {
	NiPoint3 toReturn = location;
	if (m_NavMesh != nullptr) {
		float pos[3];
		pos[0] = location.x;
		pos[1] = location.y;
		pos[2] = location.z;

		dtPolyRef nearestRef = 0;
		float polyPickExt[3] = { halfExtent, halfExtent, halfExtent };
		float nearestPoint[3] = { 0.0f, 0.0f, 0.0f };
		const auto filter = PathFilter();

		auto hasPoly = m_NavQuery->findNearestPoly(pos, polyPickExt, &filter, &nearestRef, nearestPoint);
		if (hasPoly != DT_SUCCESS) {
			toReturn = location;
		} else {
			toReturn.x = nearestPoint[0];
			toReturn.y = nearestPoint[1];
			toReturn.z = nearestPoint[2];
		}
	}
	return toReturn;
}

float dNavMesh::GetHeightAtPoint(const NiPoint3& location, const float halfExtentsHeight) const {
	if (m_NavMesh == nullptr) {
		return location.y;
	}

	float toReturn = 0.0f;
	float pos[3];
	pos[0] = location.x;
	pos[1] = location.y;
	pos[2] = location.z;

	dtPolyRef nearestRef = 0;
	float polyPickExt[3] = { 32.0f, halfExtentsHeight, 32.0f };
	float nearestPoint[3] = { 0.0f, 0.0f, 0.0f };
	const auto filter = PathFilter();

	auto hasPoly = m_NavQuery->findNearestPoly(pos, polyPickExt, &filter, &nearestRef, nearestPoint);
	m_NavQuery->getPolyHeight(nearestRef, pos, &toReturn);
#ifdef _DEBUG
	if (toReturn != 0.0f) {
		DluAssert(toReturn == nearestPoint[1]);
	}
#endif
	if (toReturn == 0.0f) {
		// If we were unable to get the poly height, but the query returned a success, just use the height of the nearest point.
		// This is what seems to happen anyways and it is better than returning zero.
		if (hasPoly == DT_SUCCESS) {
			toReturn = nearestPoint[1];
		} else {
			toReturn = location.y;
		}
	}
	// If we failed to even find a poly, do not change the height since we have no idea what it should be.

	return toReturn;
}

std::vector<NiPoint3> dNavMesh::GetPath(const NiPoint3& startPos, const NiPoint3& endPos, float speed) {
	std::vector<NiPoint3> path;

	// Allows for non-navmesh maps (like new custom maps) to have "basic" enemies.
	if (m_NavMesh == nullptr) {
		// How many points to generate between start/end?
		// Note: not actually 100% accurate due to rounding, but worst case it causes them to go a tiny bit faster
		// than their speed value would normally allow at the end.
		int numPoints = startPos.Distance(startPos, endPos) / speed;

		path.push_back(startPos); //insert the start pos

		// Linearly interpolate between these two points:
		const auto yDist = endPos.y - startPos.y;
		// Ensure we cannot divide by zero
		const auto xDist = endPos.x - startPos.x;
		if (xDist != 0.0f) {
			for (int i = 0; i < numPoints; i++) {
				NiPoint3 newPoint{ startPos };

				newPoint.x += speed;
				newPoint.y = newPoint.y + ((yDist / xDist) * (newPoint.x - startPos.x));

				path.push_back(newPoint);
			}
		}

		path.push_back(endPos); //finally insert our end pos

		return path;
	}

	float sPos[3];
	float ePos[3];
	sPos[0] = startPos.x;
	sPos[1] = startPos.y;
	sPos[2] = startPos.z;

	ePos[0] = endPos.x;
	ePos[1] = endPos.y;
	ePos[2] = endPos.z;

	dtStatus pathFindStatus;
	dtPolyRef startRef{};
	dtPolyRef endRef{};
	float polyPickExt[3] = { 32.0f, 32.0f, 32.0f };
	const auto filter = PathFilter();

	//Find our start poly
	const auto startResult = m_NavQuery->findNearestPoly(sPos, polyPickExt, &filter, &startRef, 0);

	//Find our end poly
	const auto endResult = m_NavQuery->findNearestPoly(ePos, polyPickExt, &filter, &endRef, 0);

	pathFindStatus = DT_FAILURE;
	int m_nstraightPath = 0;
	int m_npolys = 0;
	dtPolyRef m_polys[MAX_POLYS];
	float m_straightPath[MAX_POLYS * 3];
	unsigned char m_straightPathFlags[MAX_POLYS];
	dtPolyRef m_straightPathPolys[MAX_POLYS];
	int m_straightPathOptions = 0;

	if (dtStatusSucceed(startResult) && dtStatusSucceed(endResult)) {
		m_NavQuery->findPath(startRef, endRef, sPos, ePos, &filter, m_polys, &m_npolys, MAX_POLYS);

		if (m_npolys) {
			// In case of partial path, make sure the end point is clamped to the last polygon.
			float epos[3];
			dtVcopy(epos, ePos);

			if (m_polys[m_npolys - 1] != endRef) {
				m_NavQuery->closestPointOnPoly(m_polys[m_npolys - 1], ePos, epos, 0);
			}

			m_NavQuery->findStraightPath(sPos, epos, m_polys, m_npolys,
				m_straightPath, m_straightPathFlags,
				m_straightPathPolys, &m_nstraightPath, MAX_POLYS, m_straightPathOptions);

			// At this point we have our path. Copy it to the path store
			int nIndex = 0;
			for (int nVert = 0; nVert < m_nstraightPath; nVert++) {
				NiPoint3 newPoint{ m_straightPath[nIndex++], m_straightPath[nIndex++], m_straightPath[nIndex++] };
				path.push_back(newPoint);
			}
		}
	} else {
		m_npolys = 0;
		m_nstraightPath = 0;
	}

	return path;
}

bool dNavMesh::InitCrowd(const int32_t maxAgents, const float maxAgentRadius) {
	if (!m_NavMesh || m_Crowd) return m_Crowd != nullptr;
	m_Crowd = dtAllocCrowd();
	m_CrowdMaxRadius = maxAgentRadius;
	static uint32_t lastCrowdId = 0;
	m_CrowdId = ++lastCrowdId;
	if (!m_Crowd || !m_Crowd->init(maxAgents, maxAgentRadius, m_NavMesh)) {
		if (m_Crowd) dtFreeCrowd(m_Crowd);
		m_Crowd = nullptr;
		m_CrowdId = 0;
		LOG("Failed to make the navmesh crowd");
		return false;
	}
	// Agents use filter 0 (ToCrowdParams): the same polygons as the paths
	m_Crowd->getEditableFilter(0)->setExcludeFlags(dNavPolyFlags::EXCLUDED);
	return true;
}

void dNavMesh::UpdateCrowd(const float deltaTime) {
	UpdateTileCache();
	if (m_Crowd && deltaTime > 0.0f) m_Crowd->update(deltaTime, nullptr);
}

int32_t dNavMesh::GetCrowdAgentCount() const {
	if (!m_Crowd) return 0;
	int32_t count = 0;
	for (int32_t i = 0; i < m_Crowd->getAgentCount(); i++) {
		if (m_Crowd->getAgent(i)->active) count++;
	}
	return count;
}

bool dNavMesh::IsAgentActive(const int32_t agent) const {
	if (!m_Crowd || agent < 0 || agent >= m_Crowd->getAgentCount()) return false;
	return m_Crowd->getAgent(agent)->active;
}

int32_t dNavMesh::AddAgent(const NiPoint3& position, const dNavAgentParams& params) {
	if (!m_Crowd) return -1;
	const auto crowdParams = ToCrowdParams(params, m_CrowdMaxRadius);
	const float pos[3] = { position.x, position.y, position.z };
	const int32_t agent = m_Crowd->addAgent(pos, &crowdParams);
	if (agent < 0) return -1;
	// The crowd only looks close by; anything the paths find is fine too
	if (m_Crowd->getAgent(agent)->state == DT_CROWDAGENT_STATE_INVALID && !TeleportAgent(agent, position)) {
		m_Crowd->removeAgent(agent);
		return -1;
	}
	return agent;
}

void dNavMesh::RemoveAgent(const int32_t agent) {
	if (IsAgentActive(agent)) m_Crowd->removeAgent(agent);
}

void dNavMesh::SetAgentParams(const int32_t agent, const dNavAgentParams& params) {
	if (!IsAgentActive(agent)) return;
	const auto crowdParams = ToCrowdParams(params, m_CrowdMaxRadius);
	m_Crowd->updateAgentParameters(agent, &crowdParams);
}

bool dNavMesh::SetAgentTarget(const int32_t agent, const NiPoint3& target) {
	if (!IsAgentActive(agent)) return false;
	const float pos[3] = { target.x, target.y, target.z };
	const float extents[3] = { NAVMESH_SEARCH_EXTENT, NAVMESH_SEARCH_EXTENT, NAVMESH_SEARCH_EXTENT };
	dtPolyRef ref = 0;
	float nearest[3] = { target.x, target.y, target.z };
	const auto status = m_NavQuery->findNearestPoly(pos, extents, m_Crowd->getFilter(0), &ref, nearest);
	if (dtStatusFailed(status) || !ref) return false;
	return m_Crowd->requestMoveTarget(agent, ref, nearest);
}

bool dNavMesh::SetAgentVelocity(const int32_t agent, const NiPoint3& velocity) {
	if (!IsAgentActive(agent)) return false;
	const float vel[3] = { velocity.x, velocity.y, velocity.z };
	return m_Crowd->requestMoveVelocity(agent, vel);
}

void dNavMesh::StopAgent(const int32_t agent) {
	if (!IsAgentActive(agent)) return;
	m_Crowd->resetMoveTarget(agent);
	auto* const ag = m_Crowd->getEditableAgent(agent);
	dtVset(ag->dvel, 0, 0, 0);
	dtVset(ag->nvel, 0, 0, 0);
	dtVset(ag->vel, 0, 0, 0);
}

bool dNavMesh::TeleportAgent(const int32_t agent, const NiPoint3& position) {
	if (!IsAgentActive(agent)) return false;
	auto* const ag = m_Crowd->getEditableAgent(agent);
	const float pos[3] = { position.x, position.y, position.z };
	const float extents[3] = { NAVMESH_SEARCH_EXTENT, NAVMESH_SEARCH_EXTENT, NAVMESH_SEARCH_EXTENT };
	dtPolyRef ref = 0;
	float nearest[3] = { position.x, position.y, position.z };
	const auto status = m_NavQuery->findNearestPoly(pos, extents, m_Crowd->getFilter(ag->params.queryFilterType), &ref, nearest);
	if (dtStatusFailed(status) || !ref) {
		ag->state = DT_CROWDAGENT_STATE_INVALID;
		return false;
	}
	// As the crowd places a new agent
	ag->corridor.reset(ref, nearest);
	ag->boundary.reset();
	ag->partial = false;
	ag->topologyOptTime = 0;
	ag->targetReplanTime = 0;
	ag->nneis = 0;
	ag->ncorners = 0;
	dtVset(ag->dvel, 0, 0, 0);
	dtVset(ag->nvel, 0, 0, 0);
	dtVset(ag->vel, 0, 0, 0);
	dtVcopy(ag->npos, nearest);
	ag->desiredSpeed = 0;
	ag->state = DT_CROWDAGENT_STATE_WALKING;
	ag->targetState = DT_CROWDAGENT_TARGET_NONE;
	return true;
}

NiPoint3 dNavMesh::GetAgentPosition(const int32_t agent) const {
	if (!IsAgentActive(agent)) return NiPoint3Constant::ZERO;
	const auto* const pos = m_Crowd->getAgent(agent)->npos;
	return NiPoint3{ pos[0], pos[1], pos[2] };
}

NiPoint3 dNavMesh::GetAgentVelocity(const int32_t agent) const {
	if (!IsAgentActive(agent)) return NiPoint3Constant::ZERO;
	const auto* const vel = m_Crowd->getAgent(agent)->vel;
	return NiPoint3{ vel[0], vel[1], vel[2] };
}

namespace {
	// Where a point is across and along a footprint, from its middle, on the ground plane
	struct FootprintTest {
		const dNavFootprint& shape;
		float cosYaw;
		float sinYaw;

		explicit FootprintTest(const dNavFootprint& footprint) : shape{ footprint }, cosYaw{ std::cos(footprint.yaw) }, sinYaw{ std::sin(footprint.yaw) } {}

		bool Contains(const float x, const float z, const float grow) const {
			const float dx = x - shape.center.x;
			const float dz = z - shape.center.z;
			if (shape.shape == dNavFootprint::eShape::CYLINDER) {
				const float radius = shape.radius + grow;
				return dx * dx + dz * dz <= radius * radius;
			}
			// Its x axis is (cos, 0, -sin), its z axis (sin, 0, cos)
			const float across = dx * cosYaw - dz * sinYaw;
			const float along = dx * sinYaw + dz * cosYaw;
			return std::abs(across) <= shape.halfExtents.x + grow && std::abs(along) <= shape.halfExtents.z + grow;
		}

		float Bottom() const { return shape.shape == dNavFootprint::eShape::CYLINDER ? shape.center.y : shape.center.y - shape.halfExtents.y; }
		float Top() const { return shape.shape == dNavFootprint::eShape::CYLINDER ? shape.center.y + shape.height : shape.center.y + shape.halfExtents.y; }

		// Half its size on the ground plane, as an axis aligned box
		float HalfX() const { return shape.shape == dNavFootprint::eShape::CYLINDER ? shape.radius : std::abs(cosYaw) * shape.halfExtents.x + std::abs(sinYaw) * shape.halfExtents.z; }
		float HalfZ() const { return shape.shape == dNavFootprint::eShape::CYLINDER ? shape.radius : std::abs(sinYaw) * shape.halfExtents.x + std::abs(cosYaw) * shape.halfExtents.z; }
	};

	// How far past a shape polygons are looked for: more than any agent radius or height a mesh is made for
	constexpr float FOOTPRINT_SEARCH_MARGIN = 8.0f;
	constexpr int32_t FOOTPRINT_MAX_POLYS = 1024;
}

dNavFootprintPolys dNavMesh::FindFootprintPolys(const std::span<const dNavFootprint> shapes) const {
	dNavFootprintPolys found;
	if (!m_NavMesh || !m_NavQuery) return found;

	// Every polygon, whatever its flags now
	dtQueryFilter everything{};
	everything.setIncludeFlags(0xffff);
	everything.setExcludeFlags(0);

	for (const auto& shape : shapes) {
		const FootprintTest test(shape);
		const float bottom = test.Bottom();
		const float top = test.Top();
		const float center[3] = { shape.center.x, (bottom + top) * 0.5f, shape.center.z };
		const float extents[3] = { test.HalfX() + FOOTPRINT_SEARCH_MARGIN, (top - bottom) * 0.5f + FOOTPRINT_SEARCH_MARGIN, test.HalfZ() + FOOTPRINT_SEARCH_MARGIN };
		std::vector<dtPolyRef> polys(FOOTPRINT_MAX_POLYS);
		int32_t polyCount = 0;
		m_NavQuery->queryPolygons(center, extents, &everything, polys.data(), &polyCount, FOOTPRINT_MAX_POLYS);

		for (int32_t i = 0; i < polyCount; i++) {
			const dtMeshTile* tile = nullptr;
			const dtPoly* poly = nullptr;
			if (dtStatusFailed(m_NavMesh->getTileAndPolyByRef(polys[i], &tile, &poly))) continue;
			if (poly->getType() != DT_POLYTYPE_GROUND || poly->vertCount == 0) continue;

			// The mesh's agent: how far it keeps from walls, how tall it is, how high it steps
			const float radius = tile->header->walkableRadius;
			const float height = tile->header->walkableHeight;
			const float climb = tile->header->walkableClimb;

			float middle[3] = { 0.0f, 0.0f, 0.0f };
			bool whollyInside = true;
			for (uint8_t v = 0; v < poly->vertCount; v++) {
				const float* const vert = &tile->verts[poly->verts[v] * 3];
				dtVadd(middle, middle, vert);
				if (!test.Contains(vert[0], vert[2], radius)) whollyInside = false;
			}
			dtVscale(middle, middle, 1.0f / poly->vertCount);
			if (!test.Contains(middle[0], middle[2], radius)) continue;

			const float y = middle[1];
			if (y <= bottom + climb && y + height > bottom && top > y + climb) {
				found.blocked.push_back(polys[i]);
			} else if (whollyInside && y > bottom + climb && y <= top + climb) {
				found.surface.push_back(polys[i]);
			}
		}
	}

	// Each polygon once; one some shape stands on is blocked, not a surface
	const auto unique = [](std::vector<dNavPolyRef>& refs) {
		std::ranges::sort(refs);
		refs.erase(std::unique(refs.begin(), refs.end()), refs.end());
	};
	unique(found.blocked);
	unique(found.surface);
	std::erase_if(found.surface, [&found](const dNavPolyRef ref) { return std::ranges::binary_search(found.blocked, ref); });
	return found;
}

void dNavMesh::ResolvePolyRef(const dNavPolyRef ref, std::vector<dNavPolyRef>& out, const int32_t depth) const {
	// A polygon a tile rebuild replaced is known by the ones that took over its use (a few steps deep at most: refs
	// are reused once their salt wraps, which must not loop)
	const auto it = m_PolyAliases.find(ref);
	if (it == m_PolyAliases.end() || depth >= 8) {
		if (std::ranges::find(out, ref) == out.end()) out.push_back(ref);
		return;
	}
	for (const auto target : it->second) ResolvePolyRef(target, out, depth + 1);
}

void dNavMesh::ApplyPolyUse(const dNavPolyRef ref, const PolyUse& polyUse) {
	if (polyUse.lost) return;
	PolyUseCounts total;
	for (const auto& [origin, counts] : polyUse.origins) {
		total.blockers += counts.blockers;
		total.surfaces += counts.surfaces;
		total.supports += counts.supports;
	}
	uint16_t newFlags = polyUse.baseFlags;
	if (total.blockers > 0) newFlags |= dNavPolyFlags::BLOCKED;
	if (total.surfaces > 0 && total.supports == 0) newFlags |= dNavPolyFlags::UNSUPPORTED;
	m_NavMesh->setPolyFlags(static_cast<dtPolyRef>(ref), newFlags);
}

bool dNavMesh::ReadPolyOutline(const dNavPolyRef ref, PolyUse& polyUse) const {
	const dtMeshTile* tile = nullptr;
	const dtPoly* poly = nullptr;
	if (dtStatusFailed(m_NavMesh->getTileAndPolyByRef(static_cast<dtPolyRef>(ref), &tile, &poly)) || poly->vertCount == 0) return false;
	polyUse.vertCount = poly->vertCount;
	dtVset(polyUse.middle, 0.0f, 0.0f, 0.0f);
	for (uint8_t v = 0; v < poly->vertCount; v++) {
		const float* const vert = &tile->verts[poly->verts[v] * 3];
		dtVcopy(&polyUse.verts[v * 3], vert);
		dtVadd(polyUse.middle, polyUse.middle, vert);
	}
	dtVscale(polyUse.middle, polyUse.middle, 1.0f / poly->vertCount);
	return true;
}

void dNavMesh::ChangePolyUse(const std::span<const dNavPolyRef> polys, const eUse use, const bool add) {
	if (!m_NavMesh) return;
	std::vector<dNavPolyRef> resolved;
	for (const auto given : polys) {
		resolved.clear();
		ResolvePolyRef(given, resolved);
		for (const auto ref : resolved) {
			auto it = m_PolyUses.find(ref);
			if (it == m_PolyUses.end()) {
				if (!add) continue;
				unsigned short flags = 0;
				if (dtStatusFailed(m_NavMesh->getPolyFlags(static_cast<dtPolyRef>(ref), &flags))) continue;
				PolyUse polyUse{ .baseFlags = static_cast<uint16_t>(flags & ~dNavPolyFlags::EXCLUDED) };
				// Its outline, to find the polygons that replace it when a tile cache rebuild changes its tile
				ReadPolyOutline(ref, polyUse);
				it = m_PolyUses.emplace(ref, polyUse).first;
			}
			auto& polyUse = it->second;
			auto origin = polyUse.origins.find(given);
			if (origin == polyUse.origins.end()) {
				if (!add) continue;
				origin = polyUse.origins.emplace(given, PolyUseCounts{}).first;
			}
			uint16_t& count = use == eUse::BLOCKER ? origin->second.blockers : use == eUse::SURFACE ? origin->second.surfaces : origin->second.supports;
			if (add) count++;
			else if (count > 0) count--;
			if (origin->second.Empty()) polyUse.origins.erase(origin);

			ApplyPolyUse(ref, polyUse);
			if (polyUse.origins.empty()) m_PolyUses.erase(it);
		}
	}
}

void dNavMesh::RemapPolyUses() {
	// Uses whose polygon a tile rebuild replaced (an obstacle added or removed in its tile)
	std::vector<std::pair<dNavPolyRef, PolyUse>> stale;
	for (auto it = m_PolyUses.begin(); it != m_PolyUses.end();) {
		if (m_NavMesh->isValidPolyRef(static_cast<dtPolyRef>(it->first))) {
			++it;
			continue;
		}
		stale.emplace_back(it->first, it->second);
		it = m_PolyUses.erase(it);
	}
	if (stale.empty()) return;

	dtQueryFilter everything{};
	everything.setIncludeFlags(0xffff);
	everything.setExcludeFlags(0);
	constexpr int32_t MAX_CANDIDATES = 256;
	// How far above or below the old polygon a new one may lie and still be the same ground
	constexpr float SAME_GROUND = 1.0f;
	std::vector<dtPolyRef> candidates(MAX_CANDIDATES);
	for (auto& [oldRef, polyUse] : stale) {
		// The new polygons on the same ground: inside the old one's outline, or holding its middle (merged back)
		float bmin[3];
		float bmax[3];
		dtVcopy(bmin, polyUse.middle);
		dtVcopy(bmax, polyUse.middle);
		for (uint8_t v = 0; v < polyUse.vertCount; v++) {
			dtVmin(bmin, &polyUse.verts[v * 3]);
			dtVmax(bmax, &polyUse.verts[v * 3]);
		}
		float center[3];
		float extents[3];
		dtVlerp(center, bmin, bmax, 0.5f);
		dtVsub(extents, bmax, center);
		extents[1] += SAME_GROUND;
		int32_t count = 0;
		m_NavQuery->queryPolygons(center, extents, &everything, candidates.data(), &count, MAX_CANDIDATES);

		std::vector<dNavPolyRef> targets;
		for (int32_t i = 0; i < count; i++) {
			PolyUse candidate{};
			if (!ReadPolyOutline(candidates[i], candidate)) continue;
			if (std::abs(candidate.middle[1] - polyUse.middle[1]) > SAME_GROUND) continue;
			if (dtPointInPolygon(candidate.middle, polyUse.verts, polyUse.vertCount) || dtPointInPolygon(polyUse.middle, candidate.verts, candidate.vertCount)) {
				targets.push_back(candidates[i]);
			}
		}
		if (targets.empty()) {
			// An obstacle covers it: kept until a polygon is back there
			polyUse.lost = true;
			m_PolyUses.emplace(oldRef, polyUse);
			continue;
		}

		// Whoever holds the old ref (or one it replaced) reaches the new ones through it
		m_PolyAliases[oldRef] = targets;
		for (const auto target : targets) {
			auto it = m_PolyUses.find(target);
			if (it == m_PolyUses.end()) {
				PolyUse moved = polyUse;
				unsigned short flags = 0;
				m_NavMesh->getPolyFlags(static_cast<dtPolyRef>(target), &flags);
				moved.baseFlags = static_cast<uint16_t>(flags & ~dNavPolyFlags::EXCLUDED);
				moved.lost = false;
				ReadPolyOutline(target, moved);
				it = m_PolyUses.emplace(target, moved).first;
			} else {
				// One user's use reaches it once, however many of the old polygons it was on
				for (const auto& [origin, counts] : polyUse.origins) it->second.origins.try_emplace(origin, counts);
			}
			ApplyPolyUse(target, it->second);
		}
	}

	// Aliases that lead to no use any more are dropped
	std::erase_if(m_PolyAliases, [this](const auto& alias) {
		std::vector<dNavPolyRef> resolved;
		ResolvePolyRef(alias.first, resolved);
		return std::ranges::none_of(resolved, [this](const dNavPolyRef ref) { return m_PolyUses.contains(ref); });
	});
}

void dNavMesh::AddPolyBlocker(const std::span<const dNavPolyRef> polys) { ChangePolyUse(polys, eUse::BLOCKER, true); }
void dNavMesh::RemovePolyBlocker(const std::span<const dNavPolyRef> polys) { ChangePolyUse(polys, eUse::BLOCKER, false); }
void dNavMesh::AddPolySurface(const std::span<const dNavPolyRef> polys) { ChangePolyUse(polys, eUse::SURFACE, true); }
void dNavMesh::RemovePolySurface(const std::span<const dNavPolyRef> polys) { ChangePolyUse(polys, eUse::SURFACE, false); }
void dNavMesh::AddPolySupport(const std::span<const dNavPolyRef> polys) { ChangePolyUse(polys, eUse::SUPPORT, true); }
void dNavMesh::RemovePolySupport(const std::span<const dNavPolyRef> polys) { ChangePolyUse(polys, eUse::SUPPORT, false); }

uint16_t dNavMesh::GetPolyFlags(const dNavPolyRef poly) const {
	unsigned short flags = 0;
	if (!m_NavMesh) return 0;
	if (dtStatusFailed(m_NavMesh->getPolyFlags(static_cast<dtPolyRef>(poly), &flags))) {
		// A polygon a tile rebuild replaced: the flags of what took its place
		std::vector<dNavPolyRef> resolved;
		ResolvePolyRef(poly, resolved);
		if (resolved.size() == 1 && resolved.front() == poly) return 0;
		uint16_t combined = 0;
		for (const auto ref : resolved) {
			if (dtStatusSucceed(m_NavMesh->getPolyFlags(static_cast<dtPolyRef>(ref), &flags))) combined |= flags;
		}
		return combined;
	}
	return flags;
}

bool dNavMesh::IsPolyOpen(const dNavPolyRef poly) const {
	const auto flags = GetPolyFlags(poly);
	return flags != 0 && (flags & dNavPolyFlags::EXCLUDED) == 0;
}

dNavPolyRef dNavMesh::FindPoly(const NiPoint3& location, const float halfExtent) const {
	if (!m_NavQuery) return 0;
	dtQueryFilter everything{};
	everything.setIncludeFlags(0xffff);
	everything.setExcludeFlags(0);
	const float pos[3] = { location.x, location.y, location.z };
	const float extents[3] = { halfExtent, halfExtent, halfExtent };
	dtPolyRef ref = 0;
	float nearest[3]{};
	if (dtStatusFailed(m_NavQuery->findNearestPoly(pos, extents, &everything, &ref, nearest))) return 0;
	return ref;
}

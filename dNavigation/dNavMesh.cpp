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

#include <algorithm>

namespace {
	// How far from the navmesh a point may be to still find it (the paths use the same)
	constexpr float NAVMESH_SEARCH_EXTENT = 32.0f;
	// How strongly agents keep apart
	constexpr float CROWD_SEPARATION_WEIGHT = 2.0f;
	// Turns stay sharp corners (no ANTICIPATE_TURNS), as the object's movement always was
	constexpr unsigned char CROWD_UPDATE_FLAGS = DT_CROWD_OBSTACLE_AVOIDANCE | DT_CROWD_SEPARATION | DT_CROWD_OPTIMIZE_VIS | DT_CROWD_OPTIMIZE_TOPO;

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

dNavMesh::dNavMesh(uint32_t zoneId) {
	m_ZoneId = zoneId;

	this->LoadNavmesh();

	if (m_NavMesh) {
		m_NavQuery = dtAllocNavMeshQuery();
		m_NavQuery->init(m_NavMesh, 2048);

		LOG("Navmesh loaded successfully!");
	} else {
		LOG("Navmesh loading failed (This may be intended).");
	}
}

dNavMesh::dNavMesh(dtNavMesh* mesh) {
	m_ZoneId = 0;
	m_NavMesh = mesh;
	if (m_NavMesh) {
		m_NavQuery = dtAllocNavMeshQuery();
		m_NavQuery->init(m_NavMesh, 2048);
	}
}

dNavMesh::~dNavMesh() {
	// Clean up Recast information

	// The crowd uses the mesh: it goes first
	if (m_Crowd) dtFreeCrowd(m_Crowd);
	if (m_NavMesh) dtFreeNavMesh(m_NavMesh);
	if (m_NavQuery) dtFreeNavMeshQuery(m_NavQuery);
}


void dNavMesh::LoadNavmesh() {
	struct FPClose {
		FILE* fp{};
		~FPClose() { if (fp) fclose(fp); }
	} fp;

	std::string path = (BinaryPathFinder::GetBinaryDir() / "navmeshes/" / (std::to_string(m_ZoneId) + ".bin")).string();

	if (!BinaryIO::DoesFileExist(path)) {
		return;
	}

#ifdef _WIN32
	fopen_s(&fp.fp, path.c_str(), "rb");
#elif __APPLE__
	// macOS has 64bit file IO by default
	fp.fp = fopen(path.c_str(), "rb");
#else
	fp.fp = fopen64(path.c_str(), "rb");
#endif

	if (!fp.fp) {
		return;
	}
	// Master watches the files a world loaded (docs/WorldHotReload.md); a broken one too, so fixing it reloads the world
	ZoneFileLog::RecordFile(ZoneFileLog::eKind::NAVMESH, path);

	// Read header.
	NavMeshSetHeader header;
	size_t readLen = fread(&header, sizeof(NavMeshSetHeader), 1, fp.fp);
	if (readLen != 1) {
		return;
	}

	if (header.magic != NAVMESHSET_MAGIC) {
		return;
	}

	if (header.version != NAVMESHSET_VERSION) {
		return;
	}

	dtNavMesh* mesh = dtAllocNavMesh();
	if (!mesh) {
		return;
	}

	dtStatus status = mesh->init(&header.params);
	if (dtStatusFailed(status)) {
		return;
	}

	// Read tiles.
	for (int i = 0; i < header.numTiles; ++i) {
		NavMeshTileHeader tileHeader;
		readLen = fread(&tileHeader, sizeof(tileHeader), 1, fp.fp);
		if (readLen != 1) return;

		if (!tileHeader.tileRef || !tileHeader.dataSize)
			break;

		unsigned char* data = static_cast<unsigned char*>(dtAlloc(tileHeader.dataSize, DT_ALLOC_PERM));
		if (!data) break;
		memset(data, 0, tileHeader.dataSize);
		readLen = fread(data, tileHeader.dataSize, 1, fp.fp);
		if (readLen != 1) {
			dtFree(data);
			return;
		}

		mesh->addTile(data, tileHeader.dataSize, DT_TILE_FREE_DATA, tileHeader.tileRef, 0);
	}

	m_NavMesh = mesh;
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
		dtQueryFilter filter{};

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
	dtQueryFilter filter{};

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
	dtQueryFilter filter{};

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
	return true;
}

void dNavMesh::UpdateCrowd(const float deltaTime) {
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

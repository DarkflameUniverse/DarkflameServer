#pragma once

#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "DetourAlloc.h"

#include "dNavMesh.h"

#include <memory>

namespace NavMeshTestUtils {
	// A flat square navmesh at y = 0 from -halfSize to halfSize on x and z, one polygon (no file needed)
	inline dtNavMesh* MakeFlatMesh(const float halfSize = 50.0f) {
		constexpr float cellSize = 0.5f;
		constexpr float cellHeight = 0.5f;
		const auto cells = static_cast<unsigned short>(2.0f * halfSize / cellSize);
		// y 2 cells above bmin.y = -1: the floor at 0
		const unsigned short verts[] = {
			0, 2, 0,
			0, 2, cells,
			cells, 2, cells,
			cells, 2, 0,
		};
		constexpr int nvp = 6;
		unsigned short polys[nvp * 2];
		for (auto& value : polys) value = 0xffff;
		polys[0] = 0; polys[1] = 1; polys[2] = 2; polys[3] = 3;
		unsigned short flags[] = { 1 };
		unsigned char areas[] = { 63 };

		dtNavMeshCreateParams params{};
		params.verts = verts;
		params.vertCount = 4;
		params.polys = polys;
		params.polyFlags = flags;
		params.polyAreas = areas;
		params.polyCount = 1;
		params.nvp = nvp;
		params.walkableHeight = 2.0f;
		params.walkableRadius = 0.5f;
		params.walkableClimb = 0.9f;
		params.bmin[0] = -halfSize; params.bmin[1] = -1.0f; params.bmin[2] = -halfSize;
		params.bmax[0] = halfSize; params.bmax[1] = 1.0f; params.bmax[2] = halfSize;
		params.cs = cellSize;
		params.ch = cellHeight;
		params.buildBvTree = true;

		unsigned char* data = nullptr;
		int dataSize = 0;
		if (!dtCreateNavMeshData(&params, &data, &dataSize)) return nullptr;
		dtNavMesh* mesh = dtAllocNavMesh();
		if (!mesh || dtStatusFailed(mesh->init(data, dataSize, DT_TILE_FREE_DATA))) {
			dtFree(data);
			if (mesh) dtFreeNavMesh(mesh);
			return nullptr;
		}
		return mesh;
	}

	// A dNavMesh on the flat mesh, with its crowd
	inline std::unique_ptr<dNavMesh> MakeFlatNavMesh(const float halfSize = 50.0f, const bool withCrowd = true) {
		auto navMesh = std::make_unique<dNavMesh>(MakeFlatMesh(halfSize));
		if (withCrowd) navMesh->InitCrowd();
		return navMesh;
	}
}

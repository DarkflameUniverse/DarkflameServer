#pragma once

#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "DetourAlloc.h"

#include "dNavMesh.h"

#include <memory>
#include <vector>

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

	/**
	 * A flat strip at y = 0 of count square polygons cellLength long, each joined to the next: polygon i runs from
	 * x = i * cellLength to (i + 1) * cellLength, all from z = -width / 2 to width / 2. Made for agents of radius 0.5,
	 * height 2 and step 0.9.
	 */
	inline dtNavMesh* MakeStripMesh(const int count = 5, const float cellLength = 10.0f, const float width = 10.0f) {
		constexpr float cellSize = 0.5f;
		constexpr float cellHeight = 0.5f;
		constexpr int nvp = 6;
		constexpr unsigned short none = 0xffff;
		const auto length = static_cast<unsigned short>(cellLength / cellSize);
		const auto across = static_cast<unsigned short>(width / cellSize);
		std::vector<unsigned short> verts;
		for (int i = 0; i <= count; i++) {
			const auto x = static_cast<unsigned short>(i * length);
			// y 2 cells above bmin.y = -1: the floor at 0
			verts.insert(verts.end(), { x, 2, 0, x, 2, across });
		}
		std::vector<unsigned short> polys(static_cast<size_t>(count) * nvp * 2, none);
		for (int i = 0; i < count; i++) {
			auto* const poly = &polys[static_cast<size_t>(i) * nvp * 2];
			const auto left = static_cast<unsigned short>(2 * i);
			const auto right = static_cast<unsigned short>(2 * (i + 1));
			poly[0] = left; poly[1] = left + 1; poly[2] = right + 1; poly[3] = right;
			// The edges from vert 0 to 1 (the low x side) and 2 to 3 (the high x side) join the neighbours
			if (i > 0) poly[nvp + 0] = static_cast<unsigned short>(i - 1);
			if (i < count - 1) poly[nvp + 2] = static_cast<unsigned short>(i + 1);
		}
		std::vector<unsigned short> flags(count, 1);
		std::vector<unsigned char> areas(count, 63);

		dtNavMeshCreateParams params{};
		params.verts = verts.data();
		params.vertCount = static_cast<int>(verts.size() / 3);
		params.polys = polys.data();
		params.polyFlags = flags.data();
		params.polyAreas = areas.data();
		params.polyCount = count;
		params.nvp = nvp;
		params.walkableHeight = 2.0f;
		params.walkableRadius = 0.5f;
		params.walkableClimb = 0.9f;
		params.bmin[0] = 0.0f; params.bmin[1] = -1.0f; params.bmin[2] = -width / 2.0f;
		params.bmax[0] = count * cellLength; params.bmax[1] = 1.0f; params.bmax[2] = width / 2.0f;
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

	// A dNavMesh on the strip, with its crowd
	inline std::unique_ptr<dNavMesh> MakeStripNavMesh(const int count = 5, const float cellLength = 10.0f, const float width = 10.0f, const bool withCrowd = true) {
		auto navMesh = std::make_unique<dNavMesh>(MakeStripMesh(count, cellLength, width));
		if (withCrowd) navMesh->InitCrowd();
		return navMesh;
	}

	// A dNavMesh on the flat mesh, with its crowd
	inline std::unique_ptr<dNavMesh> MakeFlatNavMesh(const float halfSize = 50.0f, const bool withCrowd = true) {
		auto navMesh = std::make_unique<dNavMesh>(MakeFlatMesh(halfSize));
		if (withCrowd) navMesh->InitCrowd();
		return navMesh;
	}
}

#pragma once

#include "Recast.h"
#include "DetourAlloc.h"
#include "DetourNavMesh.h"
#include "DetourTileCache.h"
#include "DetourTileCacheBuilder.h"
#include "DetourExtensions.h"

#include "dNavTileCache.h"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace NavTileCacheTestUtils {
	// The test zone: flat ground at y = 0 from -HALF_SIZE to HALF_SIZE on x and z, in tiles of 32 cells of 0.3 (9.6)
	constexpr float HALF_SIZE = 24.0f;
	constexpr float CELL_SIZE = 0.3f;
	constexpr float CELL_HEIGHT = 0.2f;
	constexpr int32_t TILE_CELLS = 32;
	constexpr float AGENT_HEIGHT = 2.0f;
	constexpr float AGENT_RADIUS = 0.6f;
	constexpr float AGENT_CLIMB = 0.9f;

	struct Layer {
		dtCompressedTileRef ref;
		std::vector<unsigned char> data;
	};

	struct TileCacheSet {
		dNavTileCache::SetHeader header{};
		std::vector<Layer> layers;
	};

	// Builds the flat zone as a tile cache set, as the navmesh tool does: each tile rasterized with a border, eroded by
	// the agent radius, split into height layers and each layer compressed
	inline TileCacheSet BuildFlatSet() {
		TileCacheSet set;
		const float tileWorld = TILE_CELLS * CELL_SIZE;
		const auto tiles = static_cast<int32_t>(std::ceil(2.0f * HALF_SIZE / tileWorld));
		const float orig[3] = { -HALF_SIZE, -1.0f, -HALF_SIZE };

		rcConfig cfg{};
		cfg.cs = CELL_SIZE;
		cfg.ch = CELL_HEIGHT;
		cfg.walkableSlopeAngle = 45.0f;
		cfg.walkableHeight = static_cast<int>(std::ceil(AGENT_HEIGHT / CELL_HEIGHT));
		cfg.walkableClimb = static_cast<int>(std::floor(AGENT_CLIMB / CELL_HEIGHT));
		cfg.walkableRadius = static_cast<int>(std::ceil(AGENT_RADIUS / CELL_SIZE));
		cfg.tileSize = TILE_CELLS;
		cfg.borderSize = cfg.walkableRadius + 3;
		cfg.width = cfg.tileSize + cfg.borderSize * 2;
		cfg.height = cfg.tileSize + cfg.borderSize * 2;

		// The ground, a bit past the zone so the border cells have it too
		const float g = HALF_SIZE + 10.0f;
		const float verts[] = { -g, 0.0f, -g, -g, 0.0f, g, g, 0.0f, g, g, 0.0f, -g };
		const int tris[] = { 0, 1, 2, 0, 2, 3 };
		const unsigned char areas[] = { RC_WALKABLE_AREA, RC_WALKABLE_AREA };

		dNavTileCache::FastLzCompressor compressor;
		rcContext ctx(false);
		dtCompressedTileRef nextRef = 1;
		for (int32_t ty = 0; ty < tiles; ty++) {
			for (int32_t tx = 0; tx < tiles; tx++) {
				cfg.bmin[0] = orig[0] + tx * tileWorld - cfg.borderSize * cfg.cs;
				cfg.bmin[1] = -1.0f;
				cfg.bmin[2] = orig[2] + ty * tileWorld - cfg.borderSize * cfg.cs;
				cfg.bmax[0] = orig[0] + (tx + 1) * tileWorld + cfg.borderSize * cfg.cs;
				cfg.bmax[1] = 5.0f;
				cfg.bmax[2] = orig[2] + (ty + 1) * tileWorld + cfg.borderSize * cfg.cs;

				rcHeightfield* hf = rcAllocHeightfield();
				rcCreateHeightfield(&ctx, *hf, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch);
				rcRasterizeTriangles(&ctx, verts, 4, tris, areas, 2, *hf, cfg.walkableClimb);
				rcCompactHeightfield* chf = rcAllocCompactHeightfield();
				rcBuildCompactHeightfield(&ctx, cfg.walkableHeight, cfg.walkableClimb, *hf, *chf);
				rcFreeHeightField(hf);
				rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf);
				rcHeightfieldLayerSet* lset = rcAllocHeightfieldLayerSet();
				rcBuildHeightfieldLayers(&ctx, *chf, cfg.borderSize, cfg.walkableHeight, *lset);
				rcFreeCompactHeightfield(chf);

				for (int i = 0; i < lset->nlayers; i++) {
					const auto& layer = lset->layers[i];
					dtTileCacheLayerHeader header{};
					header.magic = DT_TILECACHE_MAGIC;
					header.version = DT_TILECACHE_VERSION;
					header.tx = tx;
					header.ty = ty;
					header.tlayer = i;
					dtVcopy(header.bmin, layer.bmin);
					dtVcopy(header.bmax, layer.bmax);
					header.width = static_cast<unsigned char>(layer.width);
					header.height = static_cast<unsigned char>(layer.height);
					header.minx = static_cast<unsigned char>(layer.minx);
					header.maxx = static_cast<unsigned char>(layer.maxx);
					header.miny = static_cast<unsigned char>(layer.miny);
					header.maxy = static_cast<unsigned char>(layer.maxy);
					header.hmin = static_cast<unsigned short>(layer.hmin);
					header.hmax = static_cast<unsigned short>(layer.hmax);

					unsigned char* data = nullptr;
					int dataSize = 0;
					if (dtStatusFailed(dtBuildTileCacheLayer(&compressor, &header, layer.heights, layer.areas, layer.cons, &data, &dataSize))) continue;
					set.layers.push_back(Layer{ nextRef++, std::vector<unsigned char>(data, data + dataSize) });
					dtFree(data);
				}
				rcFreeHeightfieldLayerSet(lset);
			}
		}

		auto& header = set.header;
		header.magic = dNavTileCache::SET_MAGIC;
		header.version = dNavTileCache::SET_VERSION;
		header.numTiles = static_cast<int32_t>(set.layers.size());
		dtVcopy(header.meshParams.orig, orig);
		header.meshParams.tileWidth = tileWorld;
		header.meshParams.tileHeight = tileWorld;
		header.meshParams.maxTiles = 128;
		header.meshParams.maxPolys = 256;
		dtVcopy(header.cacheParams.orig, orig);
		header.cacheParams.cs = CELL_SIZE;
		header.cacheParams.ch = CELL_HEIGHT;
		header.cacheParams.width = TILE_CELLS;
		header.cacheParams.height = TILE_CELLS;
		header.cacheParams.walkableHeight = AGENT_HEIGHT;
		header.cacheParams.walkableRadius = AGENT_RADIUS;
		header.cacheParams.walkableClimb = AGENT_CLIMB;
		header.cacheParams.maxSimplificationError = 1.3f;
		header.cacheParams.maxTiles = 128;
		header.cacheParams.maxObstacles = 256;
		return set;
	}

	inline void WriteSet(const TileCacheSet& set, const std::filesystem::path& path) {
		std::ofstream file(path, std::ios::binary);
		file.write(reinterpret_cast<const char*>(&set.header), sizeof(set.header));
		for (const auto& layer : set.layers) {
			const dNavTileCache::TileHeader tileHeader{ layer.ref, static_cast<int32_t>(layer.data.size()) };
			file.write(reinterpret_cast<const char*>(&tileHeader), sizeof(tileHeader));
			file.write(reinterpret_cast<const char*>(layer.data.data()), layer.data.size());
		}
	}

	// A plain navmesh file (<zone>.bin) of a single tile mesh
	inline void WritePlainNavMesh(const dtNavMesh& mesh, const std::filesystem::path& path) {
		const dtMeshTile* tile = mesh.getTile(0);
		NavMeshSetHeader header{};
		header.magic = NAVMESHSET_MAGIC;
		header.version = NAVMESHSET_VERSION;
		header.numTiles = 1;
		header.params = *mesh.getParams();
		std::ofstream file(path, std::ios::binary);
		file.write(reinterpret_cast<const char*>(&header), sizeof(header));
		const NavMeshTileHeader tileHeader{ mesh.getTileRef(tile), tile->dataSize };
		file.write(reinterpret_cast<const char*>(&tileHeader), sizeof(tileHeader));
		file.write(reinterpret_cast<const char*>(tile->data), tile->dataSize);
	}
}

#pragma once

#include <cstdint>

#include "DetourNavMesh.h"
#include "DetourTileCache.h"
#include "DetourTileCacheBuilder.h"

/**
 * A zone's navmesh as a Detour TileCache set (<zone>.tcbin): the walkable layers of each tile, compressed, from which
 * the navmesh tiles are built, and built again when an obstacle is added or removed.
 *
 * The file is the Recast demo's TempObstacles save: SetHeader, then per layer a TileHeader and its compressed bytes
 * (FastLZ), little endian.
 */
namespace dNavTileCache {
	static constexpr int32_t SET_MAGIC = 'T' << 24 | 'S' << 16 | 'E' << 8 | 'T'; // 'TSET'
	static constexpr int32_t SET_VERSION = 1;

	struct SetHeader {
		int32_t magic;
		int32_t version;
		int32_t numTiles;
		dtNavMeshParams meshParams;
		dtTileCacheParams cacheParams;
	};

	struct TileHeader {
		dtCompressedTileRef tileRef;
		int32_t dataSize;
	};

	// FastLZ, as the files are written with
	struct FastLzCompressor : public dtTileCacheCompressor {
		int maxCompressedSize(const int bufferSize) override { return static_cast<int>(static_cast<float>(bufferSize) * 1.05f) + 66; }
		dtStatus compress(const unsigned char* buffer, int bufferSize, unsigned char* compressed, int maxCompressedSize, int* compressedSize) override;
		dtStatus decompress(const unsigned char* compressed, int compressedSize, unsigned char* buffer, int maxBufferSize, int* bufferSize) override;
	};

	// The scratch memory a tile is built in, emptied before each build
	struct LinearAllocator : public dtTileCacheAlloc {
		explicit LinearAllocator(size_t capacity);
		~LinearAllocator() override;
		void reset() override { m_Top = 0; }
		void* alloc(size_t size) override;
		void free(void*) override {}

		unsigned char* m_Buffer = nullptr;
		size_t m_Capacity = 0;
		size_t m_Top = 0;
	};

	// Every walkable polygon gets flag 1 (walk), as in the plain navmesh files
	struct MeshProcess : public dtTileCacheMeshProcess {
		static constexpr uint16_t POLY_FLAG_WALK = 0x01;
		void process(dtNavMeshCreateParams* params, unsigned char* polyAreas, unsigned short* polyFlags) override;
	};
}

#include "dNavTileCache.h"

#include "DetourAlloc.h"
#include "DetourNavMeshBuilder.h"
#include "fastlz.h"

namespace dNavTileCache {
	static_assert(sizeof(dtCompressedTileRef) == 4, "the tile cache files use 32-bit refs");
	static_assert(sizeof(TileHeader) == 8);

	dtStatus FastLzCompressor::compress(const unsigned char* buffer, const int bufferSize, unsigned char* compressed, int, int* compressedSize) {
		*compressedSize = fastlz_compress(buffer, bufferSize, compressed);
		return DT_SUCCESS;
	}

	dtStatus FastLzCompressor::decompress(const unsigned char* compressed, const int compressedSize, unsigned char* buffer, const int maxBufferSize, int* bufferSize) {
		*bufferSize = fastlz_decompress(compressed, compressedSize, buffer, maxBufferSize);
		return *bufferSize <= 0 ? DT_FAILURE : DT_SUCCESS;
	}

	LinearAllocator::LinearAllocator(const size_t capacity) {
		m_Buffer = static_cast<unsigned char*>(dtAlloc(capacity, DT_ALLOC_PERM));
		m_Capacity = m_Buffer ? capacity : 0;
	}

	LinearAllocator::~LinearAllocator() {
		dtFree(m_Buffer);
	}

	void* LinearAllocator::alloc(const size_t size) {
		// Kept 8 byte aligned
		const size_t aligned = (size + 7) & ~static_cast<size_t>(7);
		if (!m_Buffer || m_Top + aligned > m_Capacity) return nullptr;
		void* const memory = m_Buffer + m_Top;
		m_Top += aligned;
		return memory;
	}

	void MeshProcess::process(dtNavMeshCreateParams* params, unsigned char* polyAreas, unsigned short* polyFlags) {
		for (int i = 0; i < params->polyCount; ++i) {
			polyFlags[i] = polyAreas[i] != DT_TILECACHE_NULL_AREA ? POLY_FLAG_WALK : 0;
		}
	}
}

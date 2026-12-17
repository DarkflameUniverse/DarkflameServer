#include <gtest/gtest.h>

#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "Sd0.h"
#include "ZCompression.h"

#include "Game.h"
#include "Logger.h"
#include "dCommonDependencies.h"

class Sd0Test : public dCommonDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
	}

	void TearDown() override {
		TearDownDependencies();
	}

	// Adds each string to an sd0 as its own chunk and returns what it uncompresses to
	static std::string RoundTrip(const std::vector<std::string>& chunks) {
		std::string sd0(Sd0::SD0_HEADER);
		for (const auto& chunk : chunks) {
			// GetMaxCompressedLength is too small for an empty chunk, which compresses to 8 bytes
			std::vector<uint8_t> compressed(ZCompression::GetMaxCompressedLength(chunk.size()) + 8);
			const auto size = ZCompression::Compress(reinterpret_cast<const uint8_t*>(chunk.data()), chunk.size(), compressed.data(), compressed.size());
			if (size < 0) throw std::runtime_error("Failed to compress a test chunk");
			sd0.append(reinterpret_cast<const char*>(&size), sizeof(size));
			sd0.append(reinterpret_cast<const char*>(compressed.data()), size);
		}
		std::istringstream stream(sd0);
		return Sd0(stream).GetAsStringUncompressed();
	}
};

TEST_F(Sd0Test, JoinsChunksThatAreNotFull) {
	EXPECT_EQ(RoundTrip({ "abc", "", "defg", "h" }), "abcdefgh");
}

TEST_F(Sd0Test, RoundTripsMoreThanOneChunk) {
	std::string data;
	while (data.size() < Sd0::MAX_UNCOMPRESSED_CHUNK_SIZE * 2 + 1000) data += std::to_string(data.size());

	std::istringstream header(Sd0::SD0_HEADER);
	Sd0 sd0(header);
	sd0.FromData(reinterpret_cast<const uint8_t*>(data.data()), data.size());
	EXPECT_EQ(sd0.GetAsStringUncompressed(), data);
}

TEST_F(Sd0Test, RejectsMoreThanTheMaxUncompressedSize) {
	std::vector<std::string> chunks(Sd0::MAX_UNCOMPRESSED_SIZE / Sd0::MAX_UNCOMPRESSED_CHUNK_SIZE, std::string(Sd0::MAX_UNCOMPRESSED_CHUNK_SIZE, 'a'));
	EXPECT_EQ(RoundTrip(chunks).size(), Sd0::MAX_UNCOMPRESSED_SIZE);

	chunks.push_back("a");
	EXPECT_EQ(RoundTrip(chunks), "");
}

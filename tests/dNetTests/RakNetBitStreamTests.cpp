#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "BitStream.h"
#include "RakMemoryOverride.h"

namespace {
	void Fill(RakNet::BitStream& bitStream, const std::vector<uint8_t>& bytes) {
		for (const auto byte : bytes) bitStream.Write(byte);
	}

	void* (*g_originalMalloc)(size_t){};
	size_t g_lastAllocationSize{};

	// Records the size of RakNet allocations so a test can check a buffer is big enough without relying on a crash
	void* RecordingMalloc(const size_t size) {
		g_lastAllocationSize = size;
		return g_originalMalloc(size);
	}
}

TEST(RakNetBitStreamTests, IgnoreBitsSkipsWithinStream) {
	RakNet::BitStream bitStream;
	Fill(bitStream, { 0x11, 0x22, 0x33 });
	bitStream.IgnoreBits(8);

	uint8_t value{};
	ASSERT_TRUE(bitStream.Read(value));
	EXPECT_EQ(value, 0x22);
}

TEST(RakNetBitStreamTests, IgnoreBitsClampsToEndOfStream) {
	RakNet::BitStream bitStream;
	Fill(bitStream, { 0x11, 0x22 });
	bitStream.IgnoreBits(100);

	EXPECT_EQ(bitStream.GetReadOffset(), bitStream.GetNumberOfBitsUsed());
	uint8_t value{};
	EXPECT_FALSE(bitStream.Read(value));
}

// readOffset + numberOfBits used to wrap, moving the read position back into the stream
TEST(RakNetBitStreamTests, IgnoreBitsHugeCountDoesNotWrap) {
	RakNet::BitStream bitStream;
	Fill(bitStream, { 0x11, 0x22, 0x33 });
	bitStream.IgnoreBits(8);
	bitStream.IgnoreBits(0xFFFFFFFF);

	EXPECT_EQ(bitStream.GetReadOffset(), bitStream.GetNumberOfBitsUsed());
	uint8_t value{};
	EXPECT_FALSE(bitStream.Read(value));
}

TEST(RakNetBitStreamTests, IgnoreBytesSkipsWithinStream) {
	RakNet::BitStream bitStream;
	Fill(bitStream, { 0x11, 0x22, 0x33 });
	bitStream.IgnoreBytes(2);

	uint8_t value{};
	ASSERT_TRUE(bitStream.Read(value));
	EXPECT_EQ(value, 0x33);
}

// BYTES_TO_BITS(0x20000001) wraps to 8, which used to skip a single byte instead of the whole stream
TEST(RakNetBitStreamTests, IgnoreBytesHugeCountDoesNotWrap) {
	RakNet::BitStream bitStream;
	Fill(bitStream, { 0x11, 0x22, 0x33, 0x44 });
	bitStream.IgnoreBytes(0x20000001);

	EXPECT_EQ(bitStream.GetReadOffset(), bitStream.GetNumberOfBitsUsed());
	uint8_t value{};
	EXPECT_FALSE(bitStream.Read(value));
}

// Read(bool&) replaced ReadBit, which read past the end of the buffer
TEST(RakNetBitStreamTests, ReadBoolFailsPastEndOfStream) {
	RakNet::BitStream bitStream;
	bitStream.Write(true);

	bool value{};
	ASSERT_TRUE(bitStream.Read(value));
	EXPECT_TRUE(value);

	value = true;
	EXPECT_FALSE(bitStream.Read(value));
	EXPECT_TRUE(value); // Left untouched on failure
}

// The buffer used to be BITS_TO_BYTES(length), an eighth of what was then written into it
TEST(RakNetBitStreamTests, ReadAlignedBytesSafeAllocReturnsFullLength) {
	std::vector<char> payload(200);
	for (size_t i = 0; i < payload.size(); i++) payload[i] = static_cast<char>(i);

	RakNet::BitStream bitStream;
	bitStream.WriteAlignedBytesSafe(payload.data(), static_cast<uint32_t>(payload.size()), 1024);

	char* result = nullptr;
	uint32_t resultLength{};
	g_originalMalloc = rakMalloc;
	g_lastAllocationSize = 0;
	rakMalloc = RecordingMalloc;
	const bool read = bitStream.ReadAlignedBytesSafeAlloc(&result, resultLength, 1024);
	rakMalloc = g_originalMalloc;

	ASSERT_TRUE(read);
	ASSERT_NE(result, nullptr);
	ASSERT_EQ(resultLength, payload.size());
	EXPECT_GE(g_lastAllocationSize, payload.size());
	EXPECT_EQ(std::vector<char>(result, result + resultLength), payload);
	rakFree(result);
}

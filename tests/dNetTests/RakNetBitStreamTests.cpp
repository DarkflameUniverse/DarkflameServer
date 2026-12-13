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

// 0x20000001 << 3 wraps to 8, so the bounds check used to pass and the copy then read 512MB past the end of the stream
TEST(RakNetBitStreamTests, ReadAlignedBytesHugeCountFails) {
	RakNet::BitStream bitStream;
	Fill(bitStream, { 0x11, 0x22, 0x33, 0x44 });

	std::vector<uint8_t> output(16);
	EXPECT_FALSE(bitStream.ReadAlignedBytes(output.data(), 0x20000001));
	EXPECT_EQ(bitStream.GetReadOffset(), 0u);
}

TEST(RakNetBitStreamTests, ReadAlignedBytesReadsExactlyToEnd) {
	RakNet::BitStream bitStream;
	Fill(bitStream, { 0x11, 0x22, 0x33, 0x44 });

	std::vector<uint8_t> output(4);
	EXPECT_FALSE(bitStream.ReadAlignedBytes(output.data(), 5));
	ASSERT_TRUE(bitStream.ReadAlignedBytes(output.data(), 4));
	EXPECT_EQ(output, std::vector<uint8_t>({ 0x11, 0x22, 0x33, 0x44 }));
}

// Same wrap as ReadAlignedBytes, through the byte-aligned path of Read(char*)
TEST(RakNetBitStreamTests, ReadCharArrayHugeCountFails) {
	RakNet::BitStream bitStream;
	Fill(bitStream, { 0x11, 0x22, 0x33, 0x44 });

	std::vector<char> output(16);
	EXPECT_FALSE(bitStream.Read(output.data(), 0x20000001));
	EXPECT_EQ(bitStream.GetReadOffset(), 0u);
}

// Off a byte boundary, Read(char*) passes numberOfBytes * 8 to ReadBits. That wrapped to 8, so it read one byte and reported success.
TEST(RakNetBitStreamTests, ReadCharArrayHugeCountFailsUnaligned) {
	RakNet::BitStream bitStream;
	bitStream.Write(true);
	Fill(bitStream, { 0x11, 0x22, 0x33, 0x44 });

	bool flag{};
	ASSERT_TRUE(bitStream.Read(flag));

	std::vector<char> output(16);
	EXPECT_FALSE(bitStream.Read(output.data(), 0x20000001));
	EXPECT_EQ(bitStream.GetReadOffset(), 1u);
}

// 8 + 0xFFFFFFF9 wraps to 1, which used to pass the bounds check and then read about 4 billion bits
TEST(RakNetBitStreamTests, ReadBitsHugeCountFails) {
	RakNet::BitStream bitStream;
	Fill(bitStream, { 0x11, 0x22, 0x33, 0x44 });

	uint8_t first{};
	ASSERT_TRUE(bitStream.Read(first));

	std::vector<uint8_t> output(16);
	EXPECT_FALSE(bitStream.ReadBits(output.data(), 0xFFFFFFF9));
	EXPECT_EQ(bitStream.GetReadOffset(), 8u);
}

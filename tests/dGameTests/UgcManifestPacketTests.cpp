#include "WorldPackets.h"

#include <gtest/gtest.h>

#include "BitStream.h"

TEST(UgcManifestPacketTests, RequestDeserialize) {
	RakNet::BitStream bitStream;
	bitStream.Write<LWOOBJID>(1152921510794154770);
	bitStream.Write<uint8_t>(3);

	WorldPackets::RequestUgcManifestInfo request;
	ASSERT_TRUE(request.Deserialize(bitStream));
	EXPECT_EQ(request.blueprintId, 1152921510794154770);
	EXPECT_EQ(request.resourceType, WorldPackets::eUgcResourceType::DDS);
	EXPECT_EQ(bitStream.GetNumberOfUnreadBits(), 0u);
}

TEST(UgcManifestPacketTests, RequestRejectsTruncated) {
	RakNet::BitStream bitStream;
	bitStream.Write<LWOOBJID>(1152921510794154770);

	WorldPackets::RequestUgcManifestInfo request;
	EXPECT_FALSE(request.Deserialize(bitStream));
}

TEST(UgcManifestPacketTests, DownloadFailedDeserialize) {
	RakNet::BitStream bitStream;
	bitStream.Write<uint32_t>(3);
	bitStream.Write<LWOOBJID>(1152921504623590533);
	bitStream.Write<uint32_t>(404);
	bitStream.Write<LWOOBJID>(1152921510794154771);

	WorldPackets::UgcDownloadFailed failed;
	ASSERT_TRUE(failed.Deserialize(bitStream));
	EXPECT_EQ(failed.resourceType, 3u);
	EXPECT_EQ(failed.blueprintId, 1152921504623590533);
	EXPECT_EQ(failed.statusCode, 404u);
	EXPECT_EQ(failed.characterId, 1152921510794154771);
	EXPECT_EQ(bitStream.GetNumberOfUnreadBits(), 0u);

	RakNet::BitStream truncated;
	truncated.Write<uint32_t>(3);
	truncated.Write<LWOOBJID>(1152921504623590533);
	truncated.Write<uint32_t>(404);
	EXPECT_FALSE(WorldPackets::UgcDownloadFailed{}.Deserialize(truncated));
}

// The client ignores the response unless it is exactly 37 bytes after the 0x53 byte: 7 of header and 30 of this
TEST(UgcManifestPacketTests, ResponseSerialize) {
	WorldPackets::UgcManifestResponse response;
	response.blueprintId = 1152921510794154770;
	response.resourceType = WorldPackets::eUgcResourceType::DDS;
	response.valid = true;
	response.fileSize = 65664;
	for (uint8_t i = 0; i < response.md5.size(); i++) response.md5[i] = 0xf0 + i;

	RakNet::BitStream bitStream;
	response.Serialize(bitStream);
	ASSERT_EQ(bitStream.GetNumberOfBytesUsed(), 30u);

	LWOOBJID blueprintId{};
	uint8_t resourceType{};
	uint8_t valid{};
	uint32_t fileSize{};
	ASSERT_TRUE(bitStream.Read(blueprintId));
	ASSERT_TRUE(bitStream.Read(resourceType));
	ASSERT_TRUE(bitStream.Read(valid));
	ASSERT_TRUE(bitStream.Read(fileSize));
	EXPECT_EQ(blueprintId, 1152921510794154770);
	EXPECT_EQ(resourceType, 3);
	EXPECT_EQ(valid, 1);
	EXPECT_EQ(fileSize, 65664u);
	for (uint8_t i = 0; i < response.md5.size(); i++) {
		uint8_t byte{};
		ASSERT_TRUE(bitStream.Read(byte));
		EXPECT_EQ(byte, 0xf0 + i);
	}
}

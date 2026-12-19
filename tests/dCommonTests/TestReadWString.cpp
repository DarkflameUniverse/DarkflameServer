#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>

#include "BitStream.h"

#include "BitStreamUtils.h"
#include "GeneralUtils.h"

TEST(dCommonTests, ReadWStringRejectsLengthPastTheEnd) {
	{
		RakNet::BitStream bitStream;
		bitStream.Write<uint32_t>(5);
		bitStream.Write(std::u16string(u"skunk"));
		EXPECT_EQ(GeneralUtils::ReadWString(bitStream), u"skunk");
	}
	for (const uint32_t length : { 6U, UINT32_MAX }) {
		RakNet::BitStream bitStream;
		bitStream.Write<uint32_t>(length);
		bitStream.Write(std::u16string(u"skunk"));
		EXPECT_EQ(GeneralUtils::ReadWString(bitStream), std::nullopt) << length;
	}
	RakNet::BitStream emptyBitStream;
	EXPECT_EQ(GeneralUtils::ReadWString(emptyBitStream), std::nullopt);
}

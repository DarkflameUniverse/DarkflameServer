#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <vector>

#include "GeneralUtils.h"

TEST(SecureRandomTests, FillsTheWholeBuffer) {
	// More than one getentropy call's worth, so the chunking is exercised too
	std::vector<uint8_t> bytes(1000);
	ASSERT_TRUE(GeneralUtils::GenerateSecureRandomBytes(bytes));

	// 1000 zero bytes from a working generator has a chance of 2^-8000
	EXPECT_FALSE(std::ranges::all_of(bytes, [](const uint8_t byte) { return byte == 0; }));
}

TEST(SecureRandomTests, CallsDiffer) {
	std::array<uint8_t, 64> first{};
	std::array<uint8_t, 64> second{};
	ASSERT_TRUE(GeneralUtils::GenerateSecureRandomBytes(first));
	ASSERT_TRUE(GeneralUtils::GenerateSecureRandomBytes(second));
	EXPECT_NE(first, second);
}

TEST(SecureRandomTests, EmptyBufferSucceeds) {
	std::span<uint8_t> empty{};
	EXPECT_TRUE(GeneralUtils::GenerateSecureRandomBytes(empty));
}

TEST(TimingSafeEqualsTests, Equal) {
	EXPECT_TRUE(GeneralUtils::TimingSafeEquals(u"", u""));
	EXPECT_TRUE(GeneralUtils::TimingSafeEquals(u"session", u"session"));

	const std::u16string highCharacters{ u'\xD800', u'\xFFFF', u'\x0001' };
	EXPECT_TRUE(GeneralUtils::TimingSafeEquals(highCharacters, highCharacters));
}

TEST(TimingSafeEqualsTests, NotEqual) {
	EXPECT_FALSE(GeneralUtils::TimingSafeEquals(u"session", u"sessioN"));
	EXPECT_FALSE(GeneralUtils::TimingSafeEquals(u"session", u"Session"));

	// Different lengths, including one being a prefix of the other
	EXPECT_FALSE(GeneralUtils::TimingSafeEquals(u"session", u"sessions"));
	EXPECT_FALSE(GeneralUtils::TimingSafeEquals(u"", u"a"));

	// A difference only in the high byte of a character
	const std::u16string low{ u'\x0041' };
	const std::u16string high{ u'\x0141' };
	EXPECT_FALSE(GeneralUtils::TimingSafeEquals(low, high));
}

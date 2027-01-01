#include <string>
#include <gtest/gtest.h>
#include <string_view>

#include "GeneralUtils.h"

class EncodingTest : public ::testing::Test {
protected:
	std::string originalWord;
	std::string_view originalWordSv;
	uint32_t out;
};

TEST_F(EncodingTest, TestEncodingHello) {
	originalWord = "Hello World!";
	originalWordSv = originalWord;

	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, 'H');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, 'e');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, 'l');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, 'l');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, 'o');
	EXPECT_EQ(GeneralUtils::details::_NextUTF8Char(originalWordSv, out), true);

	EXPECT_EQ(GeneralUtils::UTF8ToUTF16("Hello World!"), u"Hello World!");
};

TEST_F(EncodingTest, TestEncodingUmlaut) {
	originalWord = reinterpret_cast<const char*>(u8"Frühling");
	originalWordSv = originalWord;

	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'F');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'r');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'ü');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'h');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'l');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'i');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'n');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'g');
	EXPECT_EQ(GeneralUtils::details::_NextUTF8Char(originalWordSv, out), false);

	EXPECT_EQ(GeneralUtils::UTF8ToUTF16("Frühling"), u"Frühling");
};

TEST_F(EncodingTest, TestEncodingChinese) {
	originalWord = "中文字";
	originalWordSv = originalWord;

	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'中');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'文');
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, U'字');
	EXPECT_EQ(GeneralUtils::details::_NextUTF8Char(originalWordSv, out), false);

	EXPECT_EQ(GeneralUtils::UTF8ToUTF16("中文字"), u"中文字");
};

TEST_F(EncodingTest, TestEncodingEmoji) {
	originalWord = "👨‍⚖️";
	originalWordSv = originalWord;

	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, 0x1F468);
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, 0x200D);
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, 0x2696);
	GeneralUtils::details::_NextUTF8Char(originalWordSv, out); EXPECT_EQ(out, 0xFE0F);
	EXPECT_EQ(GeneralUtils::details::_NextUTF8Char(originalWordSv, out), false);

	EXPECT_EQ(GeneralUtils::UTF8ToUTF16("👨‍⚖️"), u"👨‍⚖️");
};

TEST_F(EncodingTest, ToValidUTF8KeepsValidText) {
	EXPECT_EQ(GeneralUtils::ToValidUTF8(""), "");
	EXPECT_EQ(GeneralUtils::ToValidUTF8("Hello world!"), "Hello world!");
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xD0\x9F"), "\xD0\x9F"); // Cyrillic
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xE4\xB8\xAD"), "\xE4\xB8\xAD"); // Chinese
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xF0\x9F\x91\xA8"), "\xF0\x9F\x91\xA8"); // Emoji
}

TEST_F(EncodingTest, ToValidUTF8ReplacesInvalidText) {
	EXPECT_EQ(GeneralUtils::ToValidUTF8("a\xFF" "b"), "a\xEF\xBF\xBD" "b");
	EXPECT_EQ(GeneralUtils::ToValidUTF8("a\xD0"), "a\xEF\xBF\xBD"); // Cut off in the middle of a character
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xF4\x90\x80\x80"), "\xEF\xBF\xBD"); // Above U+10FFFF
	EXPECT_EQ(GeneralUtils::ToValidUTF8(GeneralUtils::UTF16ToWTF8(std::u16string{ u'a', char16_t{ 0xD800 }, u'b' })), "a\xEF\xBF\xBD" "b"); // Lone surrogate
}

TEST_F(EncodingTest, ToValidUTF8ReplacesOverlongText) {
	// Each byte of an overlong character is replaced on its own
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xC0\xAF"), "\xEF\xBF\xBD\xEF\xBF\xBD"); // '/' in 2 bytes
	EXPECT_EQ(GeneralUtils::ToValidUTF8("a\xC0\x80" "b"), "a\xEF\xBF\xBD\xEF\xBF\xBD" "b"); // A null in 2 bytes
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xC1\xBF"), "\xEF\xBF\xBD\xEF\xBF\xBD"); // U+007F in 2 bytes
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xE0\x9F\xBF"), "\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD"); // U+07FF in 3 bytes
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xF0\x8F\xBF\xBF"), "\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD"); // U+FFFF in 4 bytes
}

TEST_F(EncodingTest, ToValidUTF8KeepsShortestEncodings) {
	// The lowest character of each length
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xC2\x80"), "\xC2\x80");
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xE0\xA0\x80"), "\xE0\xA0\x80");
	EXPECT_EQ(GeneralUtils::ToValidUTF8("\xF0\x90\x80\x80"), "\xF0\x90\x80\x80");
}

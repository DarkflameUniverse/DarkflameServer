#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <set>

#include "../TestTempDir.h"

namespace fs = std::filesystem;

TEST(TestTempDirTests, MakesANewFolderAndRemovesItWithItsContents) {
	fs::path path;
	{
		TestTempDir dir("helper");
		path = dir.Path();
		EXPECT_TRUE(fs::is_directory(path));
		EXPECT_TRUE(fs::is_empty(path));
		fs::create_directories(dir / "a" / "b");
		std::ofstream(dir / "a" / "b" / "file.txt") << "x";
		EXPECT_TRUE(fs::exists(dir / "a" / "b" / "file.txt"));
	}
	EXPECT_FALSE(fs::exists(path));
}

TEST(TestTempDirTests, SameLabelNeverGivesTheSameFolderTwice) {
	std::set<fs::path> seen;
	std::vector<std::unique_ptr<TestTempDir>> dirs;
	for (int i = 0; i < 50; i++) {
		dirs.push_back(std::make_unique<TestTempDir>("same"));
		EXPECT_TRUE(seen.insert(dirs.back()->Path()).second);
		EXPECT_TRUE(fs::is_directory(dirs.back()->Path()));
	}
}

TEST(TestTempDirTests, NamesTheTestAndTheProcess) {
	TestTempDir dir("label");
	const auto name = dir.Path().filename().string();
	EXPECT_EQ(name.rfind("dlu_label_TestTempDirTests_NamesTheTestAndTheProcess_", 0), 0u) << name;
	EXPECT_EQ(dir.Path().parent_path(), fs::temp_directory_path());
}

TEST(TestTempDirTests, DoesNotTouchAnythingOutsideItself) {
	TestTempDir neighbour("neighbour");
	std::ofstream(neighbour / "keep.txt") << "x";
	{
		TestTempDir dir("mine");
		std::ofstream(dir / "file.txt") << "y";
		dir.Clear();
		EXPECT_TRUE(fs::is_empty(dir.Path()));
		EXPECT_TRUE(fs::exists(dir.Path()));
	}
	EXPECT_TRUE(fs::exists(neighbour / "keep.txt"));
}

TEST(TestTempDirTests, ScratchFoldersAreNewAndStayForTheTest) {
	const auto first = TestTempDir::Scratch("scratch");
	const auto second = TestTempDir::Scratch("scratch");
	EXPECT_NE(first, second);
	EXPECT_TRUE(fs::is_directory(first));
	EXPECT_TRUE(fs::is_directory(second));
	EXPECT_EQ(first.parent_path(), fs::temp_directory_path());
}

class TestTempDirParamTests : public ::testing::TestWithParam<int> {};

TEST_P(TestTempDirParamTests, ParameterizedNamesHaveNoSlashes) {
	TestTempDir dir("param");
	EXPECT_EQ(dir.Path().filename().string().find('/'), std::string::npos);
	EXPECT_TRUE(fs::is_directory(dir.Path()));
}

INSTANTIATE_TEST_SUITE_P(Helper, TestTempDirParamTests, ::testing::Values(1, 2));

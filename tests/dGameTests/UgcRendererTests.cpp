#include "UgcRenderer.h"
#include "UgcModularKey.h"

#include <gtest/gtest.h>

TEST(UgcModularKeyTests, CombinationIgnoresOrderAndFormat) {
	EXPECT_EQ(UgcModularKey::Normalize("1:4715+1:4713+1:4714"), "4713-4714-4715");
	EXPECT_EQ(UgcModularKey::Normalize("4713+4714+4715"), "4713-4714-4715");
	EXPECT_EQ(UgcModularKey::CombinationId("1:4715+1:4713+1:4714"), UgcModularKey::CombinationId("1:4713+1:4714+1:4715"));
	// The same id the icons imported for testing were stored under
	EXPECT_EQ(UgcModularKey::StorageId("11189-11190-11191"), 4058819906200760882);
}

TEST(UgcModularKeyTests, UnreadableModulesHaveNoCombination) {
	EXPECT_EQ(UgcModularKey::CombinationId(""), UgcModularKey::NO_COMBINATION);
	EXPECT_EQ(UgcModularKey::CombinationId("1:abc+1:0"), UgcModularKey::NO_COMBINATION);
	// One unreadable module is enough: the others alone are another combination's
	EXPECT_EQ(UgcModularKey::Normalize("1:4713+1:2147483648"), "");
	EXPECT_EQ(UgcModularKey::Normalize("1:4713+1:-5"), "");
	EXPECT_EQ(UgcModularKey::CombinationId("1:4713+1:0"), UgcModularKey::NO_COMBINATION);
	// Empty items are not modules
	EXPECT_EQ(UgcModularKey::Normalize("1:4714+1:4713+"), "4713-4714");
}

TEST(UgcModularKeyTests, RepeatedModulesAreKept) {
	EXPECT_EQ(UgcModularKey::Normalize("1:8129+1:4713+1:8129"), "4713-8129-8129");
	EXPECT_NE(UgcModularKey::CombinationId("1:8129+1:4713+1:8129"), UgcModularKey::CombinationId("1:8129+1:4713"));
}

TEST(UgcRendererTests, RenderArgumentsRebuildTheModules) {
	const auto arguments = UgcRenderer::RenderArguments("1:4715+1:4713+1:4714", "/client", "/out/icon.rendering.dds", "/out/renderer.toml");
	const std::vector<std::string> expected{ "render", "--modules", "1:4713+1:4714+1:4715", "--client", "/client", "--output", "/out/icon.rendering.dds", "--config", "/out/renderer.toml", "--replace" };
	EXPECT_EQ(arguments, expected);

	// Anything but numbers never reaches the renderer
	EXPECT_TRUE(UgcRenderer::RenderArguments("1:4713+1:4714 --output /etc/passwd", "/client", "/out/a.dds", "/out/renderer.toml").empty());
	EXPECT_TRUE(UgcRenderer::RenderArguments("--help", "/client", "/out/a.dds", "/out/renderer.toml").empty());

	// A module used twice is rendered twice
	EXPECT_EQ(UgcRenderer::RenderArguments("1:8129+1:4713+1:8129", "/client", "/out/a.dds", "/out/renderer.toml")[2], "1:4713+1:8129+1:8129");
}

TEST(UgcRendererTests, QuoteWindowsArgument) {
	EXPECT_EQ(UgcRenderer::QuoteWindowsArgument("render"), "\"render\"");
	EXPECT_EQ(UgcRenderer::QuoteWindowsArgument("C:\\LEGO Universe\\res"), "\"C:\\LEGO Universe\\res\"");
	// A trailing backslash would escape the closing quote
	EXPECT_EQ(UgcRenderer::QuoteWindowsArgument("C:\\LEGO Universe\\"), "\"C:\\LEGO Universe\\\\\"");
	EXPECT_EQ(UgcRenderer::QuoteWindowsArgument("a\"b"), "\"a\\\"b\"");
	EXPECT_EQ(UgcRenderer::QuoteWindowsArgument("a\\\"b"), "\"a\\\\\\\"b\"");
	EXPECT_EQ(UgcRenderer::QuoteWindowsArgument(""), "\"\"");
}

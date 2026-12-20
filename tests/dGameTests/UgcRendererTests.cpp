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
	EXPECT_EQ(UgcModularKey::Normalize("1:4713+1:1234567890+1:-5"), "4713");
}

TEST(UgcRendererTests, RenderArgumentsRebuildTheModules) {
	const auto arguments = UgcRenderer::RenderArguments("1:4715+1:4713+1:4714", "/client", "/out/icon.rendering.dds", "/out/cop2.toml");
	const std::vector<std::string> expected{ "render", "--modules", "1:4713+1:4714+1:4715", "--client", "/client", "--output", "/out/icon.rendering.dds", "--config", "/out/cop2.toml", "--replace" };
	EXPECT_EQ(arguments, expected);

	// Anything but numbers never reaches cop2
	EXPECT_EQ(UgcRenderer::RenderArguments("1:4713+1:4714 --output /etc/passwd", "/client", "/out/a.dds", "/out/cop2.toml")[2], "1:4713");
	EXPECT_TRUE(UgcRenderer::RenderArguments("--help", "/client", "/out/a.dds", "/out/cop2.toml").empty());
}

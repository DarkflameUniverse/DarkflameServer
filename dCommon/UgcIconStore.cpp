#include "UgcIconStore.h"

#include <string>

#include "BinaryPathFinder.h"
#include "dConfig.h"
#include "Game.h"

namespace {
	constexpr const char* DEFAULT_OUTPUT_DIR = "ugc";
}

std::filesystem::path UgcIconStore::IconPath(const std::filesystem::path& outputDir, const bool isCombination, const LWOOBJID storageId) {
	return outputDir / (isCombination ? "modular" : "models") / std::to_string(storageId % 1000) / std::to_string(storageId) / "icon.dds.sd0";
}

std::filesystem::path UgcIconStore::OutputDir() {
	const std::filesystem::path outputDir = Game::config->GetValue("ugc_output_dir", DEFAULT_OUTPUT_DIR);
	return outputDir.is_absolute() ? outputDir : BinaryPathFinder::GetBinaryDir() / outputDir;
}

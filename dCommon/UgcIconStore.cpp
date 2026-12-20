#include "UgcIconStore.h"

#include <string>

#include "BinaryPathFinder.h"
#include "dConfig.h"
#include "Game.h"

namespace {
	constexpr const char* DEFAULT_OUTPUT_DIR = "ugc";
	constexpr size_t BUCKET_DIGITS = 3;
}

std::filesystem::path UgcIconStore::IconPath(const std::filesystem::path& outputDir, const bool isCombination, const LWOOBJID storageId) {
	// With leading zeros, like the client's own folders
	auto bucket = std::to_string(storageId % 1000);
	if (bucket.size() < BUCKET_DIGITS) bucket.insert(0, BUCKET_DIGITS - bucket.size(), '0');
	return outputDir / (isCombination ? "modular" : "models") / bucket / std::to_string(storageId) / "icon.dds.sd0";
}

std::filesystem::path UgcIconStore::OutputDir() {
	const std::filesystem::path outputDir = Game::config->GetValue("ugc_output_dir", DEFAULT_OUTPUT_DIR);
	return outputDir.is_absolute() ? outputDir : BinaryPathFinder::GetBinaryDir() / outputDir;
}

#pragma once

#include <filesystem>

#include "dCommonVars.h"

/**
 * Where UGC icons are stored, shared by what makes them (the master's UgcRenderer) and what serves them (the UgcServer).
 * A player model's icon is at <ugc_output_dir>/models/<ugc id % 1000>/<ugc id>/icon.dds.sd0 and a car or rocket's at
 * <ugc_output_dir>/modular/<combination id % 1000>/<combination id>/icon.dds.sd0, the % 1000 folder with 3 digits (such as 007).
 */
namespace UgcIconStore {
	/**
	 * Where a stored icon is
	 * @param outputDir The ugc_output_dir folder
	 * @param isCombination Whether the icon is a car or rocket combination's rather than a player model's
	 * @param storageId The combination id or ugc id
	 */
	std::filesystem::path IconPath(const std::filesystem::path& outputDir, const bool isCombination, const LWOOBJID storageId);

	// The ugc_output_dir folder of sharedconfig.ini (ugc unless set), relative to the server binaries unless absolute
	std::filesystem::path OutputDir();
};

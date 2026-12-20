#pragma once

#include <string>
#include <vector>

#include "dCommonVars.h"

/**
 * Makes the icons of car and rocket builds with cop2 (https://github.com/LU-Rebuilt/cop2), an external program set by
 * ugc_renderer_path. Every build of the same modules shares the icon of its combination (UgcModularKey).
 *
 * Icons are made when a client first asks for one: its world finds no icon and tells the master (UGC_ICON_REQUEST).
 * The master renders them one at a time on a worker thread, running cop2 on the CPU against the client at client_location.
 * Each icon is stored as UgcFileServer serves it, <ugc_output_dir>/modular/<combination id % 1000>/<combination id>/icon.dds.sd0,
 * and its checksum is recorded in ugc_file_checksums, which the waiting world then answers the client with.
 * A combination that fails is not tried again for an hour.
 */
namespace UgcRenderer {
	/**
	 * The arguments cop2 is run with to render a combination's icon
	 * @param modules The modules of one of the combination's builds, as ugc_modular_build.ldf_config
	 * @return The arguments, or nothing when the modules can't be read. The modules are rebuilt from their LOTs.
	 */
	std::vector<std::string> RenderArguments(const std::string& modules, const std::string& clientPath, const std::string& outputPath, const std::string& configPath);

	// Starts the worker when ugc_renderer_path is set. Returns whether it is running.
	bool Startup();

	// A world was asked for the icon of a blueprint that has none: the icon of its combination is made if it is a car or rocket. Main thread.
	void OnIconRequested(const LWOOBJID blueprintId);

	// Stores the icons that were made. Main thread.
	void Update();

	// Stops the worker, stopping a render in progress
	void Shutdown();
};

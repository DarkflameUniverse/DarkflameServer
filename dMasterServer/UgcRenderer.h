#pragma once

#include <string>
#include <vector>

#include "dCommonVars.h"

struct SystemAddress;

/**
 * Makes the icons of car and rocket builds with an external renderer set by ugc_renderer_path, run with RenderArguments.
 * Every build of the same modules shares the icon of its combination (UgcModularKey).
 *
 * Icons are made when a client first asks for one: its world finds no icon and tells the master (UGC_ICON_REQUEST).
 * The master renders them one at a time on a worker thread, running the renderer on the CPU against the client at client_location.
 * Each icon is stored where UgcIconStore says, <ugc_output_dir>/modular/<combination id % 1000, 3 digits>/<combination id>/icon.dds.sd0,
 * and its checksum is recorded in ugc_file_checksums. The world is then told (UGC_ICON_RESPONSE) and answers the client.
 * A combination that fails is not tried again for an hour.
 */
namespace UgcRenderer {
	/**
	 * The arguments the renderer is run with to render a combination's icon:
	 * render --modules 1:<LOT>+1:<LOT>... --client <clientPath> --output <outputPath> --config <configPath> --replace
	 * The renderer writes the icon, a DDS, to outputPath, replacing any file there, and exits with 0.
	 * configPath is a TOML file of backend = "cpu" and threads = <ugc_renderer_threads>.
	 * @param modules The modules of one of the combination's builds, as ugc_modular_build.ldf_config
	 * @return The arguments, or nothing when the modules can't be read. The modules are rebuilt from their LOTs.
	 */
	std::vector<std::string> RenderArguments(const std::string& modules, const std::string& clientPath, const std::string& outputPath, const std::string& configPath);

	/**
	 * Quotes an argument for a Windows command line so the program reads it back as it is
	 * @param argument The argument, which may hold spaces, quotes and backslashes
	 * @return The argument in quotes, with its quotes and the backslashes before them escaped
	 */
	std::string QuoteWindowsArgument(const std::string& argument);

	// Starts the worker when ugc_renderer_path is set. Returns whether it is running.
	bool Startup();

	/**
	 * A world was asked for the icon of a blueprint that has none, or the UGC server found its file deleted. Main thread.
	 * The world is answered with UGC_ICON_RESPONSE once the icon of the blueprint's combination is made, or at once when it won't be.
	 * @param world The world or UGC server that asked
	 */
	void OnIconRequested(const SystemAddress& world, const LWOOBJID blueprintId);

	// Stores the icons that were made and answers the worlds waiting for them. Main thread.
	void Update();

	// Stops the worker, stopping a render in progress
	void Shutdown();

#ifndef _WIN32
	/**
	 * The master reaped a child. A renderer's exit is kept for the worker, which can't wait for it once it is reaped. Main thread.
	 * @param pid The child, as waitpid returned it
	 * @param status Its status from waitpid
	 */
	void OnChildReaped(const int32_t pid, const int32_t status);
#endif
};

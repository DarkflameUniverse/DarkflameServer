#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>

#include "dCommonVars.h"

/**
 * Serves the UGC files the game client downloads when its UGCUSE3DSERVICES is off (its default), over HTTP on
 * ugc_http_port (2008 unless set). The client asks its world for a file's MD5 and size (UgcManifest), then downloads
 * <UGCSERVERDIR>/BrickModels/UserMade/<id % 1000, 3 digits>/<id, 20 digits>.<ext>.sd0 from UGCSERVERIP and UGCSERVERPORT.
 *
 * Only icons (dds) are served. A blueprint's icon is found through ugc_file_checksums: a player model's is stored at
 * <ugc_output_dir>/models/<ugc id % 1000>/<ugc id>/icon.dds.sd0 and a car or rocket's at
 * <ugc_output_dir>/modular/<combination id % 1000>/<combination id>/icon.dds.sd0, written by whatever made the icon.
 * A file that isn't there is answered with 404: the client goes without that icon and keeps playing.
 */
namespace UgcFileServer {
	// The file a client download path asks for
	struct Request {
		LWOOBJID blueprintId{};
		std::string_view extension; // lxfml, nif, hkx or dds
	};

	/**
	 * Reads a client download path
	 * @param uri The path, lowercase
	 * @return The request, or nothing when the path is not a UGC download or is malformed
	 */
	std::optional<Request> ParseRequest(const std::string_view uri);

	/**
	 * Where a stored icon is
	 * @param outputDir The ugc_output_dir folder
	 * @param isCombination Whether the icon is a car or rocket combination's rather than a player model's
	 * @param storageId The combination id or ugc id
	 */
	std::filesystem::path IconPath(const std::filesystem::path& outputDir, const bool isCombination, const LWOOBJID storageId);

	// The ugc_output_dir folder, relative to the server binaries unless absolute
	std::filesystem::path OutputDir();

	// Starts the HTTP server unless ugc_http_port is 0. Returns whether it is running.
	bool Startup();
};

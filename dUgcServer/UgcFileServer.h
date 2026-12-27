#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

#include "dCommonVars.h"

/**
 * Serves the UGC files the game client downloads when its UGCUSE3DSERVICES is off (its default), over HTTP on
 * ugc_http_port of ugcconfig.ini (2008 unless set). It runs in the UgcServer, its own process, so nothing that goes wrong
 * serving the internet can take the master down with it. The client asks its world for a file's MD5 and size (UgcManifest), then downloads
 * <UGCSERVERDIR>/BrickModels/UserMade/<id % 1000, 3 digits>/<id, 20 digits>.<ext>.sd0 from UGCSERVERIP and UGCSERVERPORT.
 *
 * Only icons (dds) are served. A blueprint's icon is found through ugc_file_checksums and is stored where UgcIconStore
 * says, written by whatever made the icon.
 * A file that isn't there is answered with 404: the client goes without that icon and keeps playing.
 * An icon whose file was deleted is reported, so it is made again and the client's next download gets it.
 */
namespace UgcFileServer {
	// Called with a blueprint whose icon is in ugc_file_checksums but whose file is gone, at most every 30 seconds for each
	using IconMissingHandler = std::function<void(const LWOOBJID blueprintId)>;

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

	// Whether ugc_http_port turns the server on, which it does unless it is 0
	bool IsOn();

	/**
	 * Starts the HTTP server
	 * @param onIconMissing Asks for a deleted icon to be made again
	 * @return Whether it is running
	 */
	bool Startup(IconMissingHandler onIconMissing);
};

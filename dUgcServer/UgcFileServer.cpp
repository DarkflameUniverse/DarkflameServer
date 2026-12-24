#include "UgcFileServer.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

#include "Database.h"
#include "dConfig.h"
#include "eHTTPMethod.h"
#include "eHTTPStatusCode.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "Logger.h"
#include "UgcIconStore.h"
#include "Web.h"

namespace {
	constexpr std::string_view USER_MADE_FOLDER = "/brickmodels/usermade/";
	constexpr std::string_view SD0_EXTENSION = ".sd0";
	constexpr size_t BUCKET_DIGITS = 3;
	constexpr size_t ID_DIGITS = 20;
	// An icon is 16 KiB, anything this big is not one
	constexpr std::uintmax_t MAX_FILE_SIZE = 4 * 1024 * 1024;
	// Used when ugcconfig.ini doesn't set them
	constexpr uint16_t DEFAULT_PORT = 2008;
	constexpr const char* DEFAULT_IP = "0.0.0.0";
	// Anyone can reach this server: a client downloads one icon at a time over one connection,
	// and its request is a single GET. Several players may share an address, each downloading the icons they lack once.
	constexpr WebConnectionLimits LIMITS{
		.maxConnections = 512,
		.maxConnectionsPerAddress = 32,
		.idleTimeoutMs = 30 * 1000,
		.maxRequestSize = 16 * 1024,
		.requestBurstPerAddress = 2048,
		.requestsPerSecondPerAddress = 64,
		// Far more than an icon, which a client reads before asking for another
		.maxQueuedReplySize = 256 * 1024
	};

	// Where blueprints' icons are, so repeated downloads don't each ask the database.
	// Icons that aren't made yet are looked up again soon, since they may be made at any time.
	constexpr auto FOUND_LIFETIME = std::chrono::minutes(10);
	constexpr auto NOT_FOUND_LIFETIME = std::chrono::seconds(10);
	constexpr size_t MAX_CACHED = 8192;

	struct CachedIcon {
		std::optional<IUgc::FileChecksum> checksum;
		std::chrono::steady_clock::time_point expires{};
	};

	// A deleted icon is reported again after this, in case it couldn't be made
	constexpr auto REPORT_INTERVAL = std::chrono::seconds(30);

	std::filesystem::path g_OutputDir;
	std::map<LWOOBJID, CachedIcon> g_IconCache;
	UgcFileServer::IconMissingHandler g_OnIconMissing;
	// When each deleted icon may be reported again, so it is asked for once while it is made
	std::map<LWOOBJID, std::chrono::steady_clock::time_point> g_NextReport;

	std::optional<IUgc::FileChecksum> FindIcon(const LWOOBJID blueprintId) {
		const auto now = std::chrono::steady_clock::now();
		if (const auto cached = g_IconCache.find(blueprintId); cached != g_IconCache.end() && now < cached->second.expires) return cached->second.checksum;

		if (g_IconCache.size() >= MAX_CACHED) {
			std::erase_if(g_IconCache, [now](const auto& entry) { return now >= entry.second.expires; });
			if (g_IconCache.size() >= MAX_CACHED) g_IconCache.clear();
		}

		auto checksum = Database::Get()->GetUgcFileChecksum(blueprintId, "icon.dds");
		const auto lifetime = checksum ? std::chrono::steady_clock::duration(FOUND_LIFETIME) : std::chrono::steady_clock::duration(NOT_FOUND_LIFETIME);
		g_IconCache[blueprintId] = { .checksum = checksum, .expires = now + lifetime };
		return checksum;
	}

	// Asks for a deleted icon to be made again
	void ReportMissing(const LWOOBJID blueprintId) {
		if (!g_OnIconMissing) return;

		const auto now = std::chrono::steady_clock::now();
		if (const auto next = g_NextReport.find(blueprintId); next != g_NextReport.end() && now < next->second) return;

		if (g_NextReport.size() >= MAX_CACHED && !g_NextReport.contains(blueprintId)) {
			std::erase_if(g_NextReport, [now](const auto& entry) { return now >= entry.second; });
			if (g_NextReport.size() >= MAX_CACHED) g_NextReport.clear();
		}
		g_NextReport[blueprintId] = now + REPORT_INTERVAL;
		g_OnIconMissing(blueprintId);
	}

	bool IsDigits(const std::string_view text) {
		return !text.empty() && std::ranges::all_of(text, [](const char c) { return c >= '0' && c <= '9'; });
	}

	void Reply(HTTPReply& reply, const eHTTPStatusCode status, std::string message = "") {
		reply.status = status;
		reply.message = std::move(message);
		// Errors look like the web server's own 404, so they tell nothing about which paths are icons
		reply.contentType = status == eHTTPStatusCode::OK ? "application/octet-stream" : "text/plain";
	}

	bool HandleDownload(HTTPReply& reply, const std::string_view uri) {
		const auto request = UgcFileServer::ParseRequest(uri);
		if (!request) return false;

		if (request->extension != "dds") {
			LOG_DEBUG("UGC download %.*s: only icons are served", static_cast<int>(uri.size()), uri.data());
			Reply(reply, eHTTPStatusCode::NOT_FOUND);
			return true;
		}

		const auto checksum = FindIcon(request->blueprintId);
		if (!checksum) {
			LOG_DEBUG("UGC download %.*s: blueprint %llu has no icon", static_cast<int>(uri.size()), uri.data(), request->blueprintId);
			Reply(reply, eHTTPStatusCode::NOT_FOUND);
			return true;
		}

		const auto path = UgcIconStore::IconPath(g_OutputDir, checksum->owner == IUgc::eFileOwner::COMBINATION, checksum->storageId);
		std::error_code error;
		const auto size = std::filesystem::file_size(path, error);
		if (error || size > MAX_FILE_SIZE) {
			LOG("The icon of blueprint %llu is not at %s", request->blueprintId, path.string().c_str());
			// Deleted: made again, for the client's next download
			if (error) ReportMissing(request->blueprintId);
			Reply(reply, eHTTPStatusCode::NOT_FOUND);
			return true;
		}

		std::ifstream file(path, std::ios::binary);
		std::string data(size, '\0');
		if (!file.read(data.data(), static_cast<std::streamsize>(data.size()))) {
			LOG("Failed to read the icon of blueprint %llu from %s", request->blueprintId, path.string().c_str());
			Reply(reply, eHTTPStatusCode::NOT_FOUND);
			return true;
		}

		LOG_DEBUG("UGC download %.*s: sent %zu bytes", static_cast<int>(uri.size()), uri.data(), data.size());
		Reply(reply, eHTTPStatusCode::OK, std::move(data));
		return true;
	}
}

std::optional<UgcFileServer::Request> UgcFileServer::ParseRequest(const std::string_view uri) {
	// Whatever folder UGCSERVERDIR names comes before this
	const auto folder = uri.find(USER_MADE_FOLDER);
	if (folder == std::string_view::npos) return std::nullopt;

	auto rest = uri.substr(folder + USER_MADE_FOLDER.size());
	if (!rest.ends_with(SD0_EXTENSION)) return std::nullopt;
	rest.remove_suffix(SD0_EXTENSION.size());

	// <bucket>/<id>.<extension>
	const auto slash = rest.find('/');
	if (slash != BUCKET_DIGITS) return std::nullopt;
	const auto bucketText = rest.substr(0, slash);
	const auto fileName = rest.substr(slash + 1);
	const auto dot = fileName.find('.');
	if (dot != ID_DIGITS) return std::nullopt;
	const auto idText = fileName.substr(0, dot);
	const auto extension = fileName.substr(dot + 1);
	if (!IsDigits(bucketText) || !IsDigits(idText)) return std::nullopt;
	if (extension != "lxfml" && extension != "nif" && extension != "hkx" && extension != "dds") return std::nullopt;

	const auto bucket = GeneralUtils::TryParse<uint32_t>(bucketText);
	const auto id = GeneralUtils::TryParse<LWOOBJID>(idText);
	if (!bucket || !id || *id <= 0 || *id % 1000 != *bucket) return std::nullopt;

	return Request{ .blueprintId = *id, .extension = extension };
}

bool UgcFileServer::IsOn() {
	// Only 0 turns it off
	return Game::config->GetValue<uint16_t>("ugc_http_port", DEFAULT_PORT) != 0;
}

bool UgcFileServer::Startup(IconMissingHandler onIconMissing) {
	const auto port = Game::config->GetValue<uint16_t>("ugc_http_port", DEFAULT_PORT);
	if (port == 0) return false;

	g_OutputDir = UgcIconStore::OutputDir();
	g_OnIconMissing = std::move(onIconMissing);

	const auto ip = Game::config->GetValue("ugc_http_ip", DEFAULT_IP);
	// Nothing but icon downloads is served to the internet
	if (!Game::web.Startup(ip, port, true)) return false;

	Game::web.SetConnectionLimits(LIMITS);
	Game::web.RegisterHTTPPathHandler(eHTTPMethod::GET, HandleDownload);
	LOG("Serving UGC icons from %s", g_OutputDir.string().c_str());
	return true;
}

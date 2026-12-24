#include "UgcManifest.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

#include "RakNetTypes.h"

#include "BitStreamUtils.h"
#include "Database.h"
#include "dServer.h"
#include "dConfig.h"
#include "Game.h"
#include "Logger.h"
#include "MessageType/Master.h"
#include "TokenBucket.h"
#include "UgcIconStore.h"
#include "WorldPackets.h"

namespace {
	// How often requests nobody answered are looked for, how long they wait at most and how many there can be.
	// The master answers every request and the UGC server is soon started again, so these only matter when they can't.
	constexpr auto EXPIRY_INTERVAL = std::chrono::seconds(5);
	constexpr auto MAX_WAIT = std::chrono::minutes(15);
	constexpr size_t MAX_WAITING = 4096;
	constexpr size_t MAX_WAITING_PER_CLIENT = 256;

	// How many icons a client may ask for at once, and how fast once it has. A client asks once for each build and model it sees.
	constexpr float REQUEST_BURST = 1024.0f;
	constexpr float REQUESTS_PER_SECOND = 32.0f;

	constexpr std::string_view ICON_FILE = "icon.dds";

	// Icons' checksums, so requests don't each ask the database and the master. A made icon doesn't change.
	// The master's no is kept briefly, since it may make the icon soon: it can be busy or have failed before.
	constexpr auto FOUND_LIFETIME = std::chrono::minutes(10);
	constexpr auto NO_ICON_LIFETIME = std::chrono::seconds(10);
	constexpr size_t MAX_CACHED = 8192;

	struct CachedIcon {
		// Not set when the master said it has no icon
		std::optional<IUgc::FileChecksum> checksum;
		std::chrono::steady_clock::time_point expires{};
	};

	struct Waiting {
		SystemAddress sysAddr;
		LWOOBJID blueprintId{};
		std::chrono::steady_clock::time_point since{};
		// Known once the icon is made: it then only waits for the UGC server to serve icons
		std::optional<IUgc::FileChecksum> checksum;
	};

	std::vector<Waiting> g_Waiting;
	// As the master told it last. A client sent to download an icon while the UGC server can't be reached is logged out.
	bool g_IsUgcServerUp{};
	std::chrono::steady_clock::time_point g_NextExpiry{};
	// Only of clients with a user, which are forgotten when they disconnect
	std::map<SystemAddress, TokenBucket> g_RequestLimits;
	std::map<LWOOBJID, CachedIcon> g_IconCache;

	// Keeps a blueprint's checksum, or that it has no icon when checksum isn't set
	void Cache(const LWOOBJID blueprintId, const std::optional<IUgc::FileChecksum>& checksum) {
		const auto now = std::chrono::steady_clock::now();
		if (g_IconCache.size() >= MAX_CACHED && !g_IconCache.contains(blueprintId)) {
			std::erase_if(g_IconCache, [now](const auto& entry) { return now >= entry.second.expires; });
			if (g_IconCache.size() >= MAX_CACHED) g_IconCache.clear();
		}

		const auto lifetime = checksum ? std::chrono::steady_clock::duration(FOUND_LIFETIME) : std::chrono::steady_clock::duration(NO_ICON_LIFETIME);
		g_IconCache[blueprintId] = { .checksum = checksum, .expires = now + lifetime };
	}

	// Whether the icon's file is there to be downloaded
	bool IsStored(const IUgc::FileChecksum& checksum) {
		std::error_code error;
		return std::filesystem::is_regular_file(UgcIconStore::IconPath(UgcIconStore::OutputDir(), checksum.owner == IUgc::eFileOwner::COMBINATION, checksum.storageId), error);
	}

	bool IsManifestOn() {
		return Game::config && Game::config->GetValue("ugc_manifest") == "1";
	}

	std::optional<uint8_t> HexDigit(const char c) {
		if (c >= '0' && c <= '9') return c - '0';
		if (c >= 'a' && c <= 'f') return c - 'a' + 10;
		if (c >= 'A' && c <= 'F') return c - 'A' + 10;
		return std::nullopt;
	}

	// The MD5 as bytes from its 32 hex digits
	std::optional<std::array<uint8_t, 16>> ParseMd5(const std::string_view hex) {
		std::array<uint8_t, 16> md5{};
		if (hex.size() != md5.size() * 2) return std::nullopt;

		for (size_t i = 0; i < md5.size(); i++) {
			const auto high = HexDigit(hex[i * 2]);
			const auto low = HexDigit(hex[i * 2 + 1]);
			if (!high || !low) return std::nullopt;
			md5[i] = (*high << 4) | *low;
		}

		return md5;
	}

	// Answers an icon's request with its checksum
	void Answer(const SystemAddress& sysAddr, const LWOOBJID blueprintId, const IUgc::FileChecksum& checksum) {
		WorldPackets::UgcManifestResponse response;
		response.blueprintId = blueprintId;
		response.resourceType = WorldPackets::eUgcResourceType::DDS;
		const auto md5 = ParseMd5(checksum.md5);
		if (md5) {
			response.valid = true;
			response.fileSize = checksum.size;
			response.md5 = *md5;
		} else {
			// Not valid: the client uses the icon it has, or downloads it when it has none
			LOG("The stored icon checksum of blueprint %llu is not an MD5: %s", blueprintId, checksum.md5.c_str());
		}

		WorldPackets::SendUgcManifestResponse(sysAddr, response);
		LOG_DEBUG("Sent the icon manifest of blueprint %llu: %s, %u bytes", blueprintId, response.valid ? checksum.md5.c_str() : "not known", response.fileSize);
	}
}

void UgcManifest::OnRequest(const SystemAddress& sysAddr, const LWOOBJID blueprintId, const WorldPackets::eUgcResourceType resourceType) {
	if (sysAddr == UNASSIGNED_SYSTEM_ADDRESS || !IsManifestOn() || resourceType != WorldPackets::eUgcResourceType::DDS) return;

	// Before anything is looked up. Every client gets the same limit, so each request is just dropped past it.
	const auto now = TokenBucket::Clock::now();
	auto limit = g_RequestLimits.find(sysAddr);
	if (limit == g_RequestLimits.end()) limit = g_RequestLimits.emplace(sysAddr, TokenBucket(REQUEST_BURST, REQUESTS_PER_SECOND, now)).first;
	if (!limit->second.TryTake(now)) {
		LOG_DEBUG("%s asks for too many icons, not answering it for blueprint %llu", sysAddr.ToString(), blueprintId);
		return;
	}

	// Already waiting: answered when the master answers or the UGC server serves icons
	const auto isSame = [&sysAddr, blueprintId](const Waiting& waiting) { return waiting.sysAddr == sysAddr && waiting.blueprintId == blueprintId; };
	if (std::ranges::any_of(g_Waiting, isSame)) return;

	std::optional<IUgc::FileChecksum> checksum;
	bool isCached = false;
	if (const auto cached = g_IconCache.find(blueprintId); cached != g_IconCache.end() && now < cached->second.expires) {
		// The master said it has no icon: the client goes without, as it did then
		if (!cached->second.checksum) return;
		checksum = cached->second.checksum;
		isCached = true;
	} else {
		checksum = Database::Get()->GetUgcFileChecksum(blueprintId, ICON_FILE);
	}

	// Checked every time, cached or not. Its file was deleted: asked of the master as if it was never made, which makes it again.
	if (checksum && !IsStored(*checksum)) {
		LOG_DEBUG("The icon of blueprint %llu was deleted, asking for it again", blueprintId);
		g_IconCache.erase(blueprintId);
		checksum.reset();
	} else if (checksum && !isCached) {
		Cache(blueprintId, checksum);
	}

	if (checksum && g_IsUgcServerUp) {
		Answer(sysAddr, blueprintId, *checksum);
		return;
	}

	// Not made yet, or not served: answered once it is. Nothing is pushed out to make room, so no client can drop the requests of others.
	const auto isClients = [&sysAddr](const Waiting& waiting) { return waiting.sysAddr == sysAddr; };
	if (g_Waiting.size() >= MAX_WAITING || static_cast<size_t>(std::ranges::count_if(g_Waiting, isClients)) >= MAX_WAITING_PER_CLIENT) {
		LOG_DEBUG("Too many icons are waiting, %s is not waiting for the icon of blueprint %llu", sysAddr.ToString(), blueprintId);
		return;
	}

	// The master is asked once for every client waiting for the same icon to be made
	const auto isAskedOf = [blueprintId](const Waiting& waiting) { return waiting.blueprintId == blueprintId && !waiting.checksum; };
	const bool isAsked = checksum || std::ranges::any_of(g_Waiting, isAskedOf);
	g_Waiting.push_back({ .sysAddr = sysAddr, .blueprintId = blueprintId, .since = std::chrono::steady_clock::now(), .checksum = std::move(checksum) });
	if (isAsked) return;

	// The master makes it if it can
	CBITSTREAM;
	BitStreamUtils::WriteHeader(bitStream, ServiceType::MASTER, MessageType::Master::UGC_ICON_REQUEST);
	bitStream.Write(blueprintId);
	Game::server->SendToMaster(bitStream);
	LOG_DEBUG("The icon of blueprint %llu is not made yet, waiting for it", blueprintId);
}

void UgcManifest::OnIconResponse(const LWOOBJID blueprintId, const bool made) {
	const auto isAskedOf = [blueprintId](const Waiting& waiting) { return waiting.blueprintId == blueprintId && !waiting.checksum; };
	if (!std::ranges::any_of(g_Waiting, isAskedOf)) return;

	// Looked up once for all of its clients
	const auto checksum = made ? Database::Get()->GetUgcFileChecksum(blueprintId, ICON_FILE) : std::nullopt;
	if (made && !checksum) LOG("The master made the icon of blueprint %llu, but its checksum is not stored", blueprintId);
	Cache(blueprintId, checksum);

	std::erase_if(g_Waiting, [&](Waiting& waiting) {
		if (!isAskedOf(waiting)) return false;
		// Without an icon nothing is answered: the client goes without
		if (!checksum) return true;
		if (g_IsUgcServerUp) {
			Answer(waiting.sysAddr, blueprintId, *checksum);
			return true;
		}

		waiting.checksum = checksum;
		return false;
	});
}

void UgcManifest::OnUgcServerStatus(const bool isUp) {
	if (isUp == g_IsUgcServerUp) return;

	g_IsUgcServerUp = isUp;
	LOG_DEBUG("The UGC server %s", isUp ? "serves icons" : "does not serve icons, holding icon answers until it does");
	if (!isUp) return;

	std::erase_if(g_Waiting, [](const Waiting& waiting) {
		if (!waiting.checksum) return false;
		Answer(waiting.sysAddr, waiting.blueprintId, *waiting.checksum);
		return true;
	});
}

void UgcManifest::Update() {
	if (g_Waiting.empty()) return;

	const auto now = std::chrono::steady_clock::now();
	if (now < g_NextExpiry) return;
	g_NextExpiry = now + EXPIRY_INTERVAL;

	std::erase_if(g_Waiting, [now](const Waiting& waiting) { return now - waiting.since > MAX_WAIT; });
}

void UgcManifest::OnCharacterSelect(const SystemAddress& sysAddr) {
	std::erase_if(g_Waiting, [&sysAddr](const Waiting& waiting) { return waiting.sysAddr == sysAddr; });
}

void UgcManifest::OnDisconnect(const SystemAddress& sysAddr) {
	OnCharacterSelect(sysAddr);
	g_RequestLimits.erase(sysAddr);
}

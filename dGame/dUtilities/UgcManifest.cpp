#include "UgcManifest.h"

#include <algorithm>
#include <array>
#include <chrono>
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
#include "WorldPackets.h"

namespace {
	// How often the waiting requests are looked up again, how long they wait at most and how many there can be
	constexpr auto RETRY_INTERVAL = std::chrono::seconds(5);
	constexpr auto MAX_WAIT = std::chrono::minutes(15);
	constexpr size_t MAX_WAITING = 512;
	constexpr size_t MAX_WAITING_PER_CLIENT = 256;

	constexpr std::string_view ICON_FILE = "icon.dds";

	struct Waiting {
		SystemAddress sysAddr;
		LWOOBJID blueprintId{};
		std::chrono::steady_clock::time_point since{};
	};

	std::vector<Waiting> g_Waiting;
	std::chrono::steady_clock::time_point g_NextRetry{};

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

	// Answers an icon's request when its checksum is known, false when it isn't (yet)
	bool TryAnswer(const SystemAddress& sysAddr, const LWOOBJID blueprintId) {
		const auto checksum = Database::Get()->GetUgcFileChecksum(blueprintId, ICON_FILE);
		if (!checksum) return false;

		WorldPackets::UgcManifestResponse response;
		response.blueprintId = blueprintId;
		response.resourceType = WorldPackets::eUgcResourceType::DDS;
		const auto md5 = ParseMd5(checksum->md5);
		if (md5) {
			response.valid = true;
			response.fileSize = checksum->size;
			response.md5 = *md5;
		} else {
			// Not valid: the client uses the icon it has, or downloads it when it has none
			LOG("The stored icon checksum of blueprint %llu is not an MD5: %s", blueprintId, checksum->md5.c_str());
		}

		WorldPackets::SendUgcManifestResponse(sysAddr, response);
		LOG_DEBUG("Sent the icon manifest of blueprint %llu: %s, %u bytes", blueprintId, response.valid ? checksum->md5.c_str() : "not known", response.fileSize);
		return true;
	}
}

void UgcManifest::OnRequest(const SystemAddress& sysAddr, const LWOOBJID blueprintId, const WorldPackets::eUgcResourceType resourceType) {
	if (sysAddr == UNASSIGNED_SYSTEM_ADDRESS || !IsManifestOn() || resourceType != WorldPackets::eUgcResourceType::DDS) return;

	// Already waiting: Update answers it
	const auto isSame = [&sysAddr, blueprintId](const Waiting& waiting) { return waiting.sysAddr == sysAddr && waiting.blueprintId == blueprintId; };
	if (std::ranges::any_of(g_Waiting, isSame)) return;

	if (TryAnswer(sysAddr, blueprintId)) return;

	// Not made yet: answered once it is
	const auto isClients = [&sysAddr](const Waiting& waiting) { return waiting.sysAddr == sysAddr; };
	if (std::ranges::count_if(g_Waiting, isClients) >= MAX_WAITING_PER_CLIENT) {
		LOG_DEBUG("%s is waiting for too many icons, not waiting for the icon of blueprint %llu", sysAddr.ToString(), blueprintId);
		return;
	}

	if (g_Waiting.size() >= MAX_WAITING) g_Waiting.erase(g_Waiting.begin());
	g_Waiting.push_back({ .sysAddr = sysAddr, .blueprintId = blueprintId, .since = std::chrono::steady_clock::now() });

	// The master makes it if it can
	CBITSTREAM;
	BitStreamUtils::WriteHeader(bitStream, ServiceType::MASTER, MessageType::Master::UGC_ICON_REQUEST);
	bitStream.Write(blueprintId);
	Game::server->SendToMaster(bitStream);
	LOG_DEBUG("The icon of blueprint %llu is not made yet, waiting for it", blueprintId);
}

void UgcManifest::Update() {
	if (g_Waiting.empty()) return;

	const auto now = std::chrono::steady_clock::now();
	if (now < g_NextRetry) return;
	g_NextRetry = now + RETRY_INTERVAL;

	std::erase_if(g_Waiting, [now](const Waiting& waiting) {
		return now - waiting.since > MAX_WAIT || TryAnswer(waiting.sysAddr, waiting.blueprintId);
	});
}

void UgcManifest::OnDisconnect(const SystemAddress& sysAddr) {
	std::erase_if(g_Waiting, [&sysAddr](const Waiting& waiting) { return waiting.sysAddr == sysAddr; });
}

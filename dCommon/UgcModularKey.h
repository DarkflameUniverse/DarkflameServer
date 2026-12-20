#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "dCommonVars.h"

/**
 * Cars and rockets are made of a fixed set of modules, so every build of the same modules shares one icon: the icon of
 * its combination. A combination is the build's module LOTs, sorted, and is stored under an id made from them, so it is
 * the same however a build's modules are written and needs no table of its own.
 */
namespace UgcModularKey {
	// The combination id of builds whose modules can't be read. Nothing is made for it.
	constexpr LWOOBJID NO_COMBINATION = -1;

	/**
	 * The module LOTs of a ugc_modular_build.ldf_config, such as "1:4713+1:4714+1:4715"
	 * @return The LOTs in their order, or nothing when any module can't be read. Empty items, such as after a trailing '+', are skipped.
	 */
	inline std::optional<std::vector<LOT>> Lots(const std::string_view ldf) {
		std::vector<LOT> lots;
		size_t start = 0;
		while (start <= ldf.size()) {
			auto end = ldf.find('+', start);
			if (end == std::string_view::npos) end = ldf.size();
			auto item = ldf.substr(start, end - start);
			start = end + 1;
			if (item.empty()) continue;
			if (const auto colon = item.find(':'); colon != std::string_view::npos) item.remove_prefix(colon + 1);

			// At most 9 digits, so it fits in a LOT
			const bool isLot = !item.empty() && item.size() <= 9 && std::ranges::all_of(item, [](const char c) { return c >= '0' && c <= '9'; });
			if (!isLot) return std::nullopt;

			LOT lot = 0;
			for (const char c : item) lot = lot * 10 + (c - '0');
			if (lot == 0) return std::nullopt;
			lots.push_back(lot);
		}

		return lots;
	}

	// The sorted LOTs of a build's modules joined by '-', such as "4713-4714-4715". A module used twice is in it twice. Empty when they can't be read.
	inline std::string Normalize(const std::string_view ldf) {
		auto lots = Lots(ldf);
		if (!lots) return "";
		std::ranges::sort(*lots);

		std::string key;
		for (const auto lot : *lots) {
			if (!key.empty()) key += '-';
			key += std::to_string(lot);
		}

		return key;
	}

	// The id a combination is stored under: FNV-1a of its key, positive and never 0
	inline LWOOBJID StorageId(const std::string_view key) {
		uint64_t hash = 14695981039346656037ULL;
		for (const char c : key) hash = (hash ^ static_cast<uint8_t>(c)) * 1099511628211ULL;
		hash &= 0x3FFFFFFFFFFFFFFFULL;
		return static_cast<LWOOBJID>(hash == 0 ? 1 : hash);
	}

	// The combination id of a build's modules, NO_COMBINATION when they can't be read
	inline LWOOBJID CombinationId(const std::string_view ldf) {
		const auto key = Normalize(ldf);
		return key.empty() ? NO_COMBINATION : StorageId(key);
	}
};

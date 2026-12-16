#ifndef __PROPERTYTEMPLATERULES__H__
#define __PROPERTYTEMPLATERULES__H__

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ZoneFile.h"

/**
 * What a property's PropertyTemplate row decides about it, without the game around it so it can be unit tested.
 * The row's type is the property type of the level's property path (PropertyType) and its size code how the build
 * area is given (PropertyPathType).
 * A property's data carries its row's size code as it is: 1 (entire zone) has no build bounds, the others are bounded by
 * the row's path.
 */
namespace PropertyTemplateRules {
	inline bool IsHeadspace(const uint32_t type) {
		return type == static_cast<uint32_t>(PropertyType::Headspace);
	}

	// Whether the build area is the entire zone: nothing placed there is out of bounds
	inline bool IsEntireZone(const uint32_t sizeCode) {
		return sizeCode == static_cast<uint32_t>(PropertyPathType::EntireZone);
	}

	// The builder achievement a property asks for: achievementRequired 1-10 picks one of these missions, 0 (or any
	// other value) none. The property vendor shows whether the player has completed it.
	inline std::optional<uint32_t> AchievementMission(const uint32_t achievementRequired) {
		constexpr std::array<uint32_t, 10> missions{ 268, 270, 271, 272, 273, 274, 275, 276, 278, 279 };
		if (achievementRequired < 1 || achievementRequired > missions.size()) return std::nullopt;
		return missions[achievementRequired - 1];
	}

	// The reputation multiplier of a level's property path (the first one), 1 when there is none or the path's version
	// has no multiplier
	inline float PathReputationMultiplier(const std::vector<Path>& paths) {
		for (const auto& path : paths) {
			if (path.pathType != PathType::Property) continue;
			return path.pathVersion >= 7 ? path.property.repMultiplier : 1.0f;
		}
		return 1.0f;
	}

	// The PropertyTemplate values a level's property path also has (the path is what the row was made from)
	struct TemplateValues {
		uint32_t sizeCode{};
		uint32_t type{};
		int64_t minimumPrice{};
		int32_t rentDuration{};
		int32_t durationType{};
		uint32_t cloneLimit{};
		uint32_t achievementRequired{};
		float zoneX{};
		float zoneY{};
		float zoneZ{};
		float maxBuildHeight{};
	};

	// The fields where a level's property path differs from the PropertyTemplate row (the row is what the server
	// uses and sends); fields a path's version does not have are not compared
	inline std::vector<std::string> Mismatches(const PropertyPath& path, const uint32_t pathVersion, const TemplateValues& row) {
		std::vector<std::string> fields;
		const auto differs = [](const float a, const float b) { return std::fabs(a - b) > 0.001f; };
		if (static_cast<uint32_t>(path.pathType) != row.sizeCode) fields.push_back("size code");
		if (path.price != row.minimumPrice) fields.push_back("price");
		if (static_cast<int64_t>(path.rentalTime) != row.rentDuration) fields.push_back("rental time");
		if (pathVersion >= 6 && static_cast<uint32_t>(path.type) != row.type) fields.push_back("type");
		if (pathVersion >= 7) {
			if (path.cloneLimit != row.cloneLimit) fields.push_back("clone limit");
			if (static_cast<int64_t>(path.rentalPeriod) != row.durationType) fields.push_back("rental period");
		}
		if (pathVersion >= 8) {
			if (static_cast<uint32_t>(path.achievementRequired) != row.achievementRequired) fields.push_back("achievement required");
			if (differs(path.playerZoneCoords.x, row.zoneX) || differs(path.playerZoneCoords.y, row.zoneY) || differs(path.playerZoneCoords.z, row.zoneZ)) {
				fields.push_back("player zone position");
			}
			if (differs(path.maxBuildHeight, row.maxBuildHeight)) fields.push_back("max build height");
		}
		return fields;
	}
}

#endif  //!__PROPERTYTEMPLATERULES__H__

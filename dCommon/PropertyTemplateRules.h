#ifndef __PROPERTYTEMPLATERULES__H__
#define __PROPERTYTEMPLATERULES__H__

#include <cstdint>

#include "ZoneFile.h"

/**
 * What a property's PropertyTemplate row decides about it, without the game around it so it can be unit tested.
 * The row's type is the property type of the level's property path (PropertyType) and its size code how the build
 * area is given (PropertyPathType).
 *
 * A Headspace (type 3) is a personal property: the whole zone is its build area, so its data says "entire zone"
 * whatever its row's size code, and the client checks no build bounds there.
 */
namespace PropertyTemplateRules {
	inline bool IsHeadspace(const uint32_t type) {
		return type == static_cast<uint32_t>(PropertyType::Headspace);
	}

	// The size code a property's data (DownloadPropertyData) carries
	inline uint32_t SizeCode(const uint32_t type, const uint32_t sizecode) {
		return IsHeadspace(type) ? static_cast<uint32_t>(PropertyPathType::EntireZone) : sizecode;
	}

	// Whether the build area is the entire zone: nothing placed there is out of bounds
	inline bool IsEntireZone(const uint32_t sizeCode) {
		return sizeCode == static_cast<uint32_t>(PropertyPathType::EntireZone);
	}
}

#endif  //!__PROPERTYTEMPLATERULES__H__

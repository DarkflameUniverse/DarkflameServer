#ifndef __PROPERTYTEMPLATERULES__H__
#define __PROPERTYTEMPLATERULES__H__

#include <cstdint>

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
}

#endif  //!__PROPERTYTEMPLATERULES__H__

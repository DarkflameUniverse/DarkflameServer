#ifndef __PROPERTYREPUTATION__H__
#define __PROPERTYREPUTATION__H__

#include <cstdint>

#include "PropertyReputationRules.h"

/**
 * Property reputation in a property world (issues #636 and #637; the algorithm is in PropertyReputationRules.h).
 * Visitors are followed per account once a minute by the property's PropertyManagementComponent; what they earn the
 * property is written to property_reputation_visits and added to properties.reputation, which the property lists, the
 * news screen's "Today's Top Properties" and the dashboard show. Off when property_reputation_enabled is 0.
 */
namespace PropertyReputation {
	// The settings (property_reputation_*)
	PropertyReputationRules::Params LoadParams();

	// How many days back a visitor's earlier visits make them count less (property_reputation_repeat_days)
	uint32_t RepeatDays();
}

#endif  //!__PROPERTYREPUTATION__H__

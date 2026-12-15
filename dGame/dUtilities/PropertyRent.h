#ifndef __PROPERTYRENT__H__
#define __PROPERTYRENT__H__

#include <cstdint>
#include <optional>
#include <string>

#include "dCommonVars.h"
#include "HotPropertySlots.h"
#include "PropertyRentRules.h"

class Entity;

/**
 * Property rent in this world (issue #943; the rules are in PropertyRentRules.h). Off unless property_rent_enabled
 * is on.
 */
namespace PropertyRent {
	bool Enabled();

	// Forgets the PropertyTemplate rows read for rent, so the next use reads them again (a new CDClient)
	void ClearTemplates();

	// The PropertyTemplate row a property world uses (see HotPropertySlots::WorldTemplate); nullptr when it has none
	const HotPropertySlots::TemplateRow* WorldTemplate(uint32_t mapId);

	// The world's rent: the template's, or the dashboard's price and period for it. nullopt: free
	std::optional<PropertyRentRules::Rate> RateFor(uint32_t mapId);

	// Charge the rent of every property the player owns that is due (a few seconds after their character loads, so
	// the client shows the coins and the mail), and make unpaid ones private once the grace period is over
	void OnOwnerLoaded(Entity* player);

	/**
	 * What renting (or claiming) a property of this world costs a player with `coins` now, as their first rent: PAID
	 * with the first period's charge and the next due date, UNPAID when they can't pay it, NOT_DUE when the world is
	 * free or rent is off.
	 */
	PropertyRentRules::Decision DecideClaim(uint32_t mapId, int64_t coins);

	// A claim was made after DecideClaim: a PAID decision's charge is taken and the property's next rent set, as when
	// rent is charged on loading
	void ApplyClaim(Entity& player, LWOOBJID propertyId, uint32_t mapId, const std::string& propertyName, const PropertyRentRules::Decision& decision);

	// The plaque's Renew by the owner: one more term is paid (PropertyRentRules::Renew) and the property's next rent set
	PropertyRentRules::Renewal Renew(Entity& player, LWOOBJID propertyId, uint32_t mapId);

	// Whether the property's rent is overdue, so it has to stay private
	bool IsOverdue(LWOOBJID propertyId, uint32_t mapId);
}

#endif  //!__PROPERTYRENT__H__

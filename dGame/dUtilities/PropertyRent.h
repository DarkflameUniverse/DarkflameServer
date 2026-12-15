#ifndef __PROPERTYRENT__H__
#define __PROPERTYRENT__H__

#include <cstdint>
#include <optional>
#include <string>

#include "dCommonVars.h"
#include "HotPropertySlots.h"
#include "PropertyRentRules.h"
#include "IPropertyContents.h"
#include "LDFFormat.h"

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

	// Starts the owner's lease checks: a few seconds after their character loads (so the client shows the notices and
	// the mail), then every minute while they are in this world
	void OnOwnerLoaded(Entity* player);

	/**
	 * The owner's lease check, for each property they own with rent: a warning tooltip as each step before the due date
	 * comes (UGG_PM_EXPIRE_WARNING), and at the due date the expiry, once: the property is made private, the expired
	 * mail is sent, and the owner told (UGG_PM_PROPERTY_JUST_EXPIRED, and UGG_PM_RENEW_NOT_ENOUGH_COINS when they can't
	 * pay). Nothing is charged: rent is paid with the plaque's Renew. A property rented while rent was off gets its
	 * first due date a week out.
	 */
	void CheckOwner(Entity& player);

	// A property notice the client localizes (strText `key`, with %(name) slots from `params`), as a 5 second tooltip
	void SendTooltip(const Entity& player, const std::string& key, const LwoNameValue& params);

	// The property world's name (ZoneTable DisplayDescription), the notices' TemplateName
	const std::string& TemplateName(uint32_t mapId);

	// Whether an expired property's models go back to their placers (property_rent_return_models, on unless "0")
	bool ReturnsModels();

	// Mails a placed model back to whoever placed it (the owner for older models), as picking it up would give it
	void MailModelBack(const IPropertyContents::Model& model, LWOOBJID ownerId);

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

	// Whether the property's lease has expired (rent on, and its due date has come): it is disabled until renewed
	bool IsExpired(LWOOBJID propertyId, uint32_t mapId);
}

#endif  //!__PROPERTYRENT__H__

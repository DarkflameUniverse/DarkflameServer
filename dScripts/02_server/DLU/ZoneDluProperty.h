#pragma once
#include "BasePropertyServer.h"

/**
 * The zone script of a property with no script of its own (maps the original game never shipped as properties).
 * Only what every property zone does: once the property is claimed, the vendor plaque goes and the client's property
 * script is told the renter, so it shows the management plaque and the border. No maelstrom, guard, flags or missions
 * besides the visit every property counts.
 */
class ZoneDluProperty : public BasePropertyServer {
public:
	void SetGameVariables(Entity* self) override;
	void BasePlayerLoaded(Entity* self, Entity* player) override;
	void BaseZonePropertyRented(Entity* self, Entity* player) const override;
	void BaseZonePropertyModelPlaced(Entity* self, Entity* player) const override {}
	void BasePlayerExit(Entity* self, Entity* player) override {}
	void BaseTimerDone(Entity* self, const std::string& timerName) override;

	// Takes the vendor plaques (the level's PropertyVendor group) down for every client; a map without them has none
	static void RemoveVendors();

	// The property's owner, or LWOOBJID_EMPTY when it is unclaimed or there is no property here
	static LWOOBJID Owner();
};

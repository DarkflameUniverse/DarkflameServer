#pragma once

#include "../ShootingGallery/ShootingGalleryTypes.h"

/**
 * Avant Gardens' shooting gallery (zone 1103, the Duck SG Cannon, LOT 7583): the zone script's CONSTANTS
 * (L_AG_ZONE_SG_SERVER.lua) and the cannon's targetSettings (L_AG_SG_CANNON_SERVER.lua).
 */
namespace AgShootingGalleryData {
	const ShootingGallery::Constants& GetConstants();
	ShootingGallery::SpawnTable GetTargetSettings();
};

#pragma once

#include "../ShootingGallery/ShootingGalleryTypes.h"

/**
 * Gnarled Forest's shooting gallery (Cannon Cove, zone 1302): the zone script's CONSTANTS (L_ZONE_SG_SERVER.lua) and
 * the cannon's targetSettings (SG_CANNON.lua).
 */
namespace GfShootingGalleryData {
	const ShootingGallery::Constants& GetConstants();
	ShootingGallery::SpawnTable GetTargetSettings();
};

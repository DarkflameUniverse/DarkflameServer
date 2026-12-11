#pragma once
#include "../ShootingGallery/ShootingGalleryZone.h"

/**
 * Avant Gardens' shooting gallery zone (L_AG_ZONE_SG_SERVER.lua, zone 1103): the shared zone script with AG's
 * constants.
 */
class AgZoneSgServer : public ShootingGalleryZone {
public:
	const ShootingGallery::Constants& GetConstants() const override;
};

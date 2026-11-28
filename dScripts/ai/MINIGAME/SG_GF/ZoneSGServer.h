#pragma once
#include "../ShootingGallery/ShootingGalleryZone.h"

/**
 * Gnarled Forest's shooting gallery zone (L_ZONE_SG_SERVER.lua, zone 1302): the shared zone script with GF's
 * constants. Its own copy of the targets (targetSettings) is not ported: nothing reads it, the cannon has its own.
 */
class ZoneSGServer : public ShootingGalleryZone {
public:
	const ShootingGallery::Constants& GetConstants() const override;
};

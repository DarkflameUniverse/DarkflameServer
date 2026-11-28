#pragma once
#include "../../ShootingGallery/ShootingGalleryCannon.h"

/**
 * Gnarled Forest's shooting gallery cannon (SG_CANNON.lua, LOT 1864): the shared cannon with GF's constants and
 * targets.
 */
class SGCannon : public ShootingGalleryCannon {
public:
	const ShootingGallery::Constants& GetConstants() const override;
	ShootingGallery::SpawnTable TargetSettings() const override;
};

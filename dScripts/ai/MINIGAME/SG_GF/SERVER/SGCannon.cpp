#include "SGCannon.h"

#include "GfShootingGalleryData.h"

const ShootingGallery::Constants& SGCannon::GetConstants() const {
	return GfShootingGalleryData::GetConstants();
}

ShootingGallery::SpawnTable SGCannon::TargetSettings() const {
	return GfShootingGalleryData::GetTargetSettings();
}

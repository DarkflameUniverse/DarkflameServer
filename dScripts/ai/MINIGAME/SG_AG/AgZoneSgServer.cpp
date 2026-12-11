#include "AgZoneSgServer.h"

#include "AgShootingGalleryData.h"

const ShootingGallery::Constants& AgZoneSgServer::GetConstants() const {
	return AgShootingGalleryData::GetConstants();
}

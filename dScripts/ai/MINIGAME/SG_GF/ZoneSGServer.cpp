#include "ZoneSGServer.h"

#include "GfShootingGalleryData.h"

const ShootingGallery::Constants& ZoneSGServer::GetConstants() const {
	return GfShootingGalleryData::GetConstants();
}

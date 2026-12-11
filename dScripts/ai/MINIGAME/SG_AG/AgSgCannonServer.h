#pragma once
#include "../ShootingGallery/ShootingGalleryCannon.h"

/**
 * Avant Gardens' shooting gallery cannon (L_AG_SG_CANNON_SERVER.lua, LOT 7583): the shared cannon with AG's constants
 * and targets, and no muzzle offset. A target that gets to the end of its path during a wave takes 1000 off the
 * score (never below 0), once per target.
 */
class AgSgCannonServer : public ShootingGalleryCannon {
public:
	static constexpr int32_t TARGET_ESCAPED_VALUE = -1000;

	const ShootingGallery::Constants& GetConstants() const override;
	ShootingGallery::SpawnTable TargetSettings() const override;

protected:
	// onNotifyObject FinishedPath: checkSpawn, then targetEscaped
	void OnTargetFinishedPath(Entity* self, Entity* target) override;

private:
	// targetEscaped
	void TargetEscaped(Entity* self);
};

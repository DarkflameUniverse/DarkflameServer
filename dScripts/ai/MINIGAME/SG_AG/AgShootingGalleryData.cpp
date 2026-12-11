#include "AgShootingGalleryData.h"

using ShootingGallery::AddSpawn;

namespace {
	ShootingGallery::Constants MakeConstants() {
		ShootingGallery::Constants constants;
		// cannon constants
		constants.CANNON_TEMPLATEID = 7583;
		constants.IMPACT_SKILLID = 396;
		constants.PROJECTILE_TEMPLATEID = 7833;
		constants.CANNON_PLAYER_OFFSET = NiPoint3(0.0f, 0.0f, -3.0f);
		constants.Reward_Model_Matrix = 157;
		constants.CANNON_VELOCITY = 220.0f;
		constants.CANNON_MIN_DISTANCE = 100.0f;
		constants.CANNON_REFIRE_RATE = 400.0f;
		// The zone lists a barrel offset of 0, 0, 0, but this cannon script never builds CANNON_BARREL_OFFSET from it,
		// so the cannon's params go out without one
		constants.CANNON_BARREL_OFFSET = std::nullopt;
		constants.CANNON_SUPER_CHARGE = 7849;
		constants.CANNON_PROJECTILE = 1822;
		constants.CANNON_SUPERCHARGE_SKILL = 398;
		constants.CANNON_SKILL = 397;
		constants.CANNON_TIMEOUT = -1.0f;
		constants.CANNON_FOV = 58.6f;
		constants.CANNON_USE_LEADERBOARDS = true;
		constants.STREAK_MOD = 2;
		// Super Charger is charged for this amount of time
		constants.ChargedTime = 10.0f;
		// The amount of points needed to super charge
		constants.ChargedPoints = 25000;
		// Model reward group name
		constants.Reward_Model_GrpName = "QBRewardGroup";
		constants.ActivityID = 7583;
		// Reward Score and Loot Matrix 1 to 5
		constants.Score_Reward = { 50000, 100000, 200000, 400000, 800000 };
		constants.Score_LootMatrix = { 279, 280, 281, 282, 283 };
		// Wave Data: AddWave(waves, 30.0, "Wave;One") and so on
		constants.waveTimeLimits = { 30.0f, 30.0f, 30.0f };
		constants.FIRST_WAVE_START_TIME = 4.0f;
		constants.IN_BETWEEN_WAVE_PAUSE = 7.0f;
		return constants;
	}
};

const ShootingGallery::Constants& AgShootingGalleryData::GetConstants() {
	static const auto constants = MakeConstants();
	return constants;
}

// L_AG_SG_CANNON_SERVER.lua: targetSettings. Stromlings (4712), Stromling Mechs (6253) and Dark Spiderlings (6359)
// on the map's Strom_n, Mech_n and Spider_n paths
ShootingGallery::SpawnTable AgShootingGalleryData::GetTargetSettings() {
	return {
		// Wave 1 Spawns
		{
			AddSpawn({ "Strom_1", "Strom_2" }, 4712, 0.0f, 2.0f, true, 1.0f, 2.0f, 4.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_5", "Strom_6" }, 4712, 0.0f, 2.0f, true, 1.0f, 2.0f, 4.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_1", "Strom_2" }, 4712, 0.0f, 2.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_5", "Strom_6" }, 4712, 2.0f, 4.0f, true, 1.0f, 2.0f, 4.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_1", "Strom_2" }, 4712, 2.0f, 4.0f, true, 1.0f, 2.0f, 4.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_3", "Strom_4" }, 4712, 12.0f, 15.0f, true, 1.0f, 2.0f, 4.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_7", "Strom_8" }, 4712, 12.0f, 15.0f, true, 1.0f, 2.0f, 4.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
		},
		// Wave 2 Spawns
		{
			AddSpawn({ "Strom_1", "Strom_2" }, 4712, 0.0f, 2.0f, true, 1.0f, 2.0f, 4.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Mech_5", "Mech_6" }, 6253, 0.0f, 2.0f, true, 1.0f, 2.0f, 3.0f, 2000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Mech_1", "Mech_2" }, 4712, 0.0f, 2.0f, true, 1.0f, 2.0f, 3.0f, 1000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_5", "Strom_6" }, 4712, 0.0f, 2.0f, true, 1.0f, 2.0f, 4.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_3", "Strom_4" }, 4712, 2.0f, 4.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_7", "Strom_8" }, 4712, 2.0f, 4.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Mech_3", "Mech_4" }, 6253, 5.0f, 10.0f, true, 1.0f, 2.0f, 3.0f, 2000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Mech_1", "Mech_2" }, 6253, 5.0f, 10.0f, true, 1.0f, 2.0f, 3.0f, 2000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_1", "Strom_2" }, 4712, 5.0f, 10.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_5", "Strom_6" }, 4712, 12.0f, 15.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
		},
		// Wave 3 Spawns
		{
			AddSpawn({ "Strom_3", "Strom_4" }, 4712, 0.0f, 2.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_7", "Strom_8" }, 4712, 0.0f, 2.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_3", "Strom_4" }, 4712, 0.0f, 2.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_7", "Strom_8" }, 4712, 0.0f, 2.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Mech_1", "Mech_2" }, 6253, 2.0f, 4.0f, true, 1.0f, 2.0f, 3.0f, 2000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Mech_5", "Mech_6" }, 6253, 2.0f, 4.0f, true, 1.0f, 2.0f, 3.0f, 2000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Mech_1", "Mech_2" }, 6253, 5.0f, 10.0f, true, 1.0f, 2.0f, 4.0f, 2000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Spider_1", "Spider_2" }, 6359, 5.0f, 10.0f, true, 1.0f, 2.0f, 4.0f, 3000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Spider_3", "Spider_4" }, 6359, 5.0f, 10.0f, true, 1.0f, 2.0f, 4.0f, 3000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_5", "Strom_6" }, 4712, 10.0f, 12.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_3", "Strom_4" }, 4712, 10.0f, 12.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Spider_1", "Spider_2" }, 6359, 10.0f, 12.0f, true, 1.0f, 2.0f, 4.0f, 3000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Strom_5", "Strom_8" }, 4712, 10.0f, 12.0f, true, 1.0f, 2.0f, 5.0f, 1000, false, 0.0f, 1.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Mech_1", "Mech_4" }, 6253, 10.0f, 12.0f, true, 1.0f, 2.0f, 4.0f, 2000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
			AddSpawn({ "Mech_2", "Mech_3" }, 6253, 12.0f, 15.0f, true, 1.0f, 2.0f, 4.0f, 2000, false, 0.0f, 4.0f, 1.0f, false, true, 0.0f),
		},
	};
}

#pragma once

#include "dCommonVars.h"
#include "NiPoint3.h"

#include <optional>
#include <string>
#include <vector>

/**
 * The data a shooting gallery runs on, as the original scripts lay it out: the zone's CONSTANTS table and the
 * cannon's spawn table (o_ShootingGallery.lua's AddSpawn / AddSpawnsForWave). One gallery's data is a thin layer over
 * the shared cannon and zone scripts.
 */
namespace ShootingGallery {
	// o_ShootingGallery.lua: AddSpawn's row. Lua mutates bRespawn (no path left) and sdLastPath (checkSpawn) on the
	// table itself, and the table lives as long as the cannon, so a cannon keeps its own copy.
	struct Spawn {
		std::vector<std::string> path{};
		LOT id = LOT_NULL;
		float initSpawnTimeMin = 0.0f;
		float initSpawnTimeMax = 0.0f;
		bool bRespawn = false;
		float minTime = 0.0f;
		float maxTime = 0.0f;
		float speed = 0.0f;
		int32_t score = 0;
		bool bChangeSpeed = false;
		float speedChangeChance = 0.0f;
		float minSpeed = 0.0f;
		float maxSpeed = 0.0f;
		bool bMovingPlatform = false;
		// AddSpawn's "Despawn On Last Waypoint" (Lua calls it despawnTime)
		bool despawnTime = false;
		float timeScore = 0.0f;
		std::optional<std::string> sdLastPath{};
	};

	// o_ShootingGallery.lua AddSpawn: [Template ID], [Initial Spawn Time Min], [Initial Spawn Time Max], [Does Respawn],
	// [Respawn Time Min], [Respawn Time Max], [Initial Speed], [Score], [Change Speed at Waypoints],
	// [Chance to Change Speed], [Min Speed], [Max Speed], [Is Moving Platform], [Despawn On Last Waypoint], [Time Score]
	inline Spawn AddSpawn(std::vector<std::string> paths, const LOT id, const float initSpawnTimeMin, const float initSpawnTimeMax,
		const bool bRespawn, const float mintime, const float maxtime, const float speed, const int32_t score, const bool bChangeSpeed,
		const float chanceChangeSpeed, const float minSpeed, const float maxSpeed, const bool bMovingPlatform, const bool despawnTime,
		const float timeScore) {
		Spawn spawn;
		spawn.path = std::move(paths);
		spawn.id = id;
		spawn.initSpawnTimeMin = initSpawnTimeMin;
		spawn.initSpawnTimeMax = initSpawnTimeMax;
		spawn.bRespawn = bRespawn;
		spawn.minTime = mintime;
		spawn.maxTime = maxtime;
		spawn.speed = speed;
		spawn.score = score;
		spawn.bChangeSpeed = bChangeSpeed;
		spawn.speedChangeChance = chanceChangeSpeed;
		spawn.minSpeed = minSpeed;
		spawn.maxSpeed = maxSpeed;
		spawn.bMovingPlatform = bMovingPlatform;
		spawn.despawnTime = despawnTime;
		spawn.timeScore = timeScore;
		return spawn;
	}

	// The spawns of each wave, wave 1 first (AddSpawnsForWave)
	using SpawnTable = std::vector<std::vector<Spawn>>;

	// sg_cannon.lua SpawnObject: what a spawn timer spawns, stored on the target as its SpawnData
	struct SpawnData {
		LOT sdTemplate = LOT_NULL;
		bool sdRespawn = false;
		float sdSpeed = 0.0f;
		int32_t sdScore = 0;
		// false in Lua when GetRandomPath found none
		std::optional<std::string> sdPath{};
		// The spawn's index in its wave (0 based here, Lua's is 1 based)
		uint32_t sdnum = 0;
		bool sdChangeSpeed = false;
		float sdSpeedChance = 0.0f;
		float sdMinSpeed = 0.0f;
		float sdMaxSpeed = 0.0f;
		bool sdMovingPlat = false;
		bool sdDespawnTime = false;
		float sdTimeScore = 0.0f;
		bool bSpawned = false;
	};

	// The zone script's CONSTANTS (the cannon reads them from the zone control)
	struct Constants {
		LOT CANNON_TEMPLATEID = LOT_NULL;
		uint32_t IMPACT_SKILLID = 0;
		LOT PROJECTILE_TEMPLATEID = LOT_NULL;
		NiPoint3 CANNON_PLAYER_OFFSET{};
		uint32_t Reward_Model_Matrix = 0;
		float CANNON_VELOCITY = 0.0f;
		float CANNON_MIN_DISTANCE = 0.0f;
		float CANNON_REFIRE_RATE = 0.0f;
		// The muzzle offset (nil when the cannon script does not build it)
		std::optional<NiPoint3> CANNON_BARREL_OFFSET{};
		// The super charged cannon ball's LOT: what shot_done names for a super charged shot
		LOT CANNON_SUPER_CHARGE = LOT_NULL;
		LOT CANNON_PROJECTILE = LOT_NULL;
		uint32_t CANNON_SUPERCHARGE_SKILL = 0;
		uint32_t CANNON_SKILL = 0;
		float CANNON_TIMEOUT = -1.0f;
		float CANNON_FOV = 0.0f;
		bool CANNON_USE_LEADERBOARDS = true;
		int32_t STREAK_MOD = 0;
		float ChargedTime = 0.0f;
		int32_t ChargedPoints = 0;
		std::string Reward_Model_GrpName{};
		uint32_t ActivityID = 0;
		// Score_Reward_1..5 and Score_LootMatrix_1..5
		std::vector<int32_t> Score_Reward{};
		std::vector<uint32_t> Score_LootMatrix{};
		// The waves' time limits (AddWave); NUM_WAVES is their count, the zone's timelimit the first one's
		std::vector<float> waveTimeLimits{};
		float FIRST_WAVE_START_TIME = 0.0f;
		float IN_BETWEEN_WAVE_PAUSE = 0.0f;

		uint32_t NUM_WAVES() const { return static_cast<uint32_t>(waveTimeLimits.size()); }
	};
};

#pragma once

#include "ShootingGalleryTypes.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

/**
 * The arithmetic of sg_cannon.lua, kept apart from its messages so it can be tested: streaks, scores, reward models,
 * paths and spawn times. Each function names the Lua it comes from.
 */
namespace ShootingGallery::Logic {
	// getCurrentBonus: the streak multiplier (streak capped at 12, divided by 3)
	int32_t GetCurrentBonus(int32_t curStreak);

	// updateStreak: which mark the client shows for a streak (only streaks 0 to 12 show one)
	enum class StreakMark { NONE, MARK1, MARK2, MARK3, UNMARK_ALL };
	StreakMark GetStreakMark(int32_t curStreak);

	// registerHit: only points of 0 or more get the streak bonus
	int32_t ApplyStreakBonus(int32_t points, int32_t curStreak);

	// registerHit: the reward model's percent (rewardF) for a total score, given the matrix's Score_Reward.
	// Above 100 it is 100; it can be 0 or less.
	float GetRewardPercent(int32_t totalScore, int32_t scoreReward);

	// RecordPlayerWaveScore: the wave's score is the total less the waves before it (playerScore[0] is wave 1)
	void RecordPlayerWaveScore(std::vector<int32_t>& playerScore, int32_t totalScore, uint32_t waveNum);

	// GetRandomPath, with Lua's quirks: a path is left out only when it is both the last path and the last random one,
	// the pick indexes the unfiltered list, and a spawn with one path that was the last random path gets none.
	// random(1, n) is math.random's whole number from 1 to n.
	std::optional<std::string> GetRandomPath(const std::vector<std::string>& paths, const std::optional<std::string>& lastPath,
		const std::optional<std::string>& lastRandomPath, const std::function<int32_t(int32_t, int32_t)>& random);

	// SpawnObject: the spawn timer's time (at least 1 s), or none when it neither spawns now nor respawns. random01 is
	// math.random(): [0, 1).
	std::optional<float> GetSpawnTime(const Spawn& spawn, bool bSpawnNow, float random01);

	// The number after a timer's prefix (string.sub(name, len + 1)), when the name starts with it
	std::optional<uint32_t> GetTimerNumber(const std::string& name, const std::string& prefix);

	// stopGame: the hit share (fired - misses) / fired, 0 with no shots
	float GetAccuracy(int32_t fired, int32_t misses);

	// showSummaryDialog: UI_Rewards, "<score>_<wave 1>_<wave 2>_<wave 3>_<shots>_<kills>_<streak>"
	std::string GetRewardsString(int32_t totalScore, const std::vector<int32_t>& playerScore, int32_t shots, int32_t kills, int32_t streak);
};

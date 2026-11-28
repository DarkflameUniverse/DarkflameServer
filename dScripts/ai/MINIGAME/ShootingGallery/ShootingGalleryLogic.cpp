#include "ShootingGalleryLogic.h"

#include <cmath>
#include <sstream>

namespace ShootingGallery::Logic {
	int32_t GetCurrentBonus(int32_t curStreak) {
		// Cap the streak
		if (curStreak > 12) curStreak = 12;
		// intdiv: math.floor(a / b)
		return static_cast<int32_t>(std::floor(curStreak / 3.0));
	}

	StreakMark GetStreakMark(const int32_t curStreak) {
		if (curStreak < 0 || curStreak >= 13) return StreakMark::NONE;
		// math.mod(curStreak, 3)
		const auto marks = curStreak % 3;
		if (marks == 1) return StreakMark::MARK1;
		if (marks == 2) return StreakMark::MARK2;
		if (marks == 0 && curStreak > 0) return StreakMark::MARK3;
		return StreakMark::UNMARK_ALL;
	}

	int32_t ApplyStreakBonus(const int32_t points, const int32_t curStreak) {
		if (points < 0) return points;
		return points + (points * GetCurrentBonus(curStreak));
	}

	float GetRewardPercent(const int32_t totalScore, const int32_t scoreReward) {
		const double rewardAmount = scoreReward / 100.0 * 3.0;
		const double rewardS = totalScore / rewardAmount;
		// round(rewardS * 3, 0): math.floor(x + 0.5)
		double rewardF = std::floor(rewardS * 3.0 + 0.5);
		if (rewardF > 100.0) rewardF = 100.0;
		return static_cast<float>(rewardF);
	}

	void RecordPlayerWaveScore(std::vector<int32_t>& playerScore, const int32_t totalScore, const uint32_t waveNum) {
		if (waveNum == 0) return;
		if (playerScore.size() < waveNum) playerScore.resize(waveNum, 0);
		int32_t score = totalScore;
		// to get the wave score we must subtract prior waves from it
		for (uint32_t wave = 1; wave < waveNum; wave++) score -= playerScore[wave - 1];
		playerScore[waveNum - 1] = score;
	}

	std::optional<std::string> GetRandomPath(const std::vector<std::string>& paths, const std::optional<std::string>& lastPathIn,
		const std::optional<std::string>& lastRandomPathIn, const std::function<int32_t(int32_t, int32_t)>& random) {
		const std::string lastRandomPath = lastRandomPathIn.value_or("");
		const std::string lastPath = lastPathIn.value_or("");

		if (paths.size() > 1) {
			int32_t newPathTableSize = 0;
			for (const auto& path : paths) {
				// if we find the lastPath or lastRandomPath then remove it from the temp table
				if (path != lastPath || path != lastRandomPath) newPathTableSize++;
			}
			// a table is always true in Lua: the pick is from the full list, up to the filtered count
			return paths.at(random(1, newPathTableSize) - 1);
		}

		if (paths.empty() || paths.front() == lastRandomPath) return std::nullopt;
		return paths.front();
	}

	std::optional<float> GetSpawnTime(const Spawn& spawn, const bool bSpawnNow, const float random01) {
		if (bSpawnNow) {
			if (spawn.initSpawnTimeMin > 0 && spawn.initSpawnTimeMax > 0) {
				float ranSpawnTime = (random01 * (spawn.initSpawnTimeMax - spawn.initSpawnTimeMin)) + spawn.initSpawnTimeMin;
				if (ranSpawnTime < 1) ranSpawnTime = 1;
				return ranSpawnTime;
			}
			return 1.0f;
		}
		if (spawn.bRespawn) {
			float ranSpawnTime = (random01 * (spawn.maxTime - spawn.minTime)) + spawn.minTime;
			if (ranSpawnTime < 1) ranSpawnTime = 1;
			return ranSpawnTime;
		}
		return std::nullopt;
	}

	std::optional<uint32_t> GetTimerNumber(const std::string& name, const std::string& prefix) {
		if (!name.starts_with(prefix)) return std::nullopt;
		const auto rest = name.substr(prefix.size());
		if (rest.empty() || rest.find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
		return static_cast<uint32_t>(std::stoul(rest));
	}

	float GetAccuracy(const int32_t fired, const int32_t misses) {
		if (fired > 0) return static_cast<float>(fired - misses) / static_cast<float>(fired);
		return 0.0f;
	}

	std::string GetRewardsString(const int32_t totalScore, const std::vector<int32_t>& playerScore, const int32_t shots, const int32_t kills, const int32_t streak) {
		std::ostringstream stream;
		stream << totalScore;
		for (size_t wave = 0; wave < 3; wave++) stream << "_" << (wave < playerScore.size() ? playerScore[wave] : 0);
		stream << "_" << shots << "_" << kills << "_" << streak;
		return stream.str();
	}
};

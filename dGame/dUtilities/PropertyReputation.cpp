#include "PropertyReputation.h"

#include "dConfig.h"
#include "Game.h"
#include "GeneralUtils.h"

namespace {
	constexpr uint32_t REPEAT_DAYS_DEFAULT = 30;

	template<typename T>
	T Setting(const std::string& key, T fallback) {
		return GeneralUtils::TryParse<T>(Game::config->GetValue(key)).value_or(fallback);
	}
}

namespace PropertyReputation {
	PropertyReputationRules::Params LoadParams() {
		PropertyReputationRules::Params params;
		params.minVisitSeconds = Setting<int64_t>("property_reputation_min_visit", params.minVisitSeconds);
		params.multiplier = Setting<double>("property_reputation_multiplier", params.multiplier);
		params.maxMinutesPerVisit = Setting<int64_t>("property_reputation_max_minutes", params.maxMinutesPerVisit);
		params.visitorDailyCap = Setting<int64_t>("property_reputation_visitor_daily_cap", params.visitorDailyCap);
		params.propertyDailyCap = Setting<int64_t>("property_reputation_daily_cap", params.propertyDailyCap);
		params.repeatFalloff = Setting<double>("property_reputation_repeat_falloff", params.repeatFalloff);
		params.requireActivity = Game::config->GetValue("property_reputation_require_activity") != "0";
		params.ignoreStaff = Game::config->GetValue("property_reputation_ignore_staff") != "0";
		params.ignoreLinked = Game::config->GetValue("property_reputation_ignore_linked") != "0";
		return params;
	}

	uint32_t RepeatDays() {
		return Setting<uint32_t>("property_reputation_repeat_days", REPEAT_DAYS_DEFAULT);
	}
}

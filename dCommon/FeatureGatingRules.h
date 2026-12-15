#ifndef FEATUREGATINGRULES_H
#define FEATUREGATINGRULES_H

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

/**
 * Whether an object's gating config lets it load, as the client decides for every object it loads.
 * A name is enabled when it is a FeatureGating feature at or below the game version, or one of the server's events
 * (event_1..event_8, sent in the login response). Without the game around it so it can be unit tested.
 */
namespace FeatureGatingRules {
	using Version = std::array<int32_t, 3>; // major, current, minor

	struct Config {
		std::string onFeature;  // gatingOnFeature
		std::string offFeature; // gatingOffFeature
		std::string events;     // gatingEvents
		bool hasEvents{};       // the gatingEvents key is there (even empty)
		bool eventsOn{};        // gatingEventsOn
		// The legacy keys (gatingValidInternal, gatingMajorReleaseID, gatingGameReleaseID, gatingHolidayEventID): any
		// present, and gatingMajorReleaseID as an integer
		bool hasLegacy{};
		std::optional<int32_t> majorRelease;
	};

	// enabled(name): the name is enabled; featureVersion(name): its FeatureGating version, if it is a feature
	inline bool Passes(Config config, const std::function<bool(std::string_view)>& enabled, const std::function<std::optional<Version>(std::string_view)>& featureVersion) {
		// The legacy keys only matter as: major release 3 without gatingEvents is the "test" feature
		if (config.hasLegacy && config.majorRelease == 3 && !config.hasEvents) config.onFeature = "test";

		const auto& on = config.onFeature;
		const auto& off = config.offFeature;
		bool pass = true;
		if (!on.empty() && !off.empty()) {
			const auto onVersion = featureVersion(on);
			const auto offVersion = featureVersion(off);
			if (!onVersion || !offVersion || *onVersion == *offVersion) pass = false;
			else if (*onVersion < *offVersion) pass = enabled(on) && !enabled(off); // came, then went
			else pass = enabled(on); // went, then came back
		} else if (!off.empty()) {
			pass = !enabled(off);
		} else if (!on.empty()) {
			pass = enabled(on);
		}
		if (!pass) return false;

		if (config.events.empty()) return true;
		bool anyEnabled = false;
		size_t start = 0;
		while (start <= config.events.size()) {
			const auto end = config.events.find_first_of(", \n", start);
			const auto name = std::string_view(config.events).substr(start, end == std::string::npos ? std::string::npos : end - start);
			if (!name.empty() && enabled(name)) anyEnabled = true;
			if (end == std::string::npos) break;
			start = end + 1;
		}
		return anyEnabled ? config.eventsOn : !config.eventsOn;
	}
}

#endif // FEATUREGATINGRULES_H

#include "FeatureGatingRules.h"

#include <gtest/gtest.h>

#include <map>
#include <set>

// The client's gating check for an object's config, against 1.10.64 data: nexustower (1.7.0) and auramar are
// features at or below the version, "test" and frostburgh2010 are not (frostburgh2010 only when sent as an event)
namespace {
	using FeatureGatingRules::Config;
	using FeatureGatingRules::Version;

	struct World {
		std::set<std::string, std::less<>> enabledNames{ "nexustower", "auramar", "olderfeature", "newerfeature" };
		std::map<std::string, Version, std::less<>> versions{
			{ "nexustower", { 1, 7, 0 } }, { "auramar", { 1, 8, 0 } }, { "test", { 9, 9, 9 } },
			{ "olderfeature", { 1, 2, 0 } }, { "newerfeature", { 1, 9, 0 } }, { "samever", { 1, 2, 0 } },
		};
		bool Passes(const Config& config) const {
			return FeatureGatingRules::Passes(config,
				[this](std::string_view name) { return enabledNames.contains(name); },
				[this](std::string_view name) -> std::optional<Version> {
					const auto it = versions.find(name);
					return it == versions.end() ? std::nullopt : std::optional<Version>(it->second);
				});
		}
	};

	Config On(std::string on) { Config c; c.onFeature = std::move(on); return c; }
	Config Off(std::string off) { Config c; c.offFeature = std::move(off); return c; }
}

TEST(FeatureGatingRulesTests, NoGatingPasses) {
	EXPECT_TRUE(World{}.Passes({}));
}

TEST(FeatureGatingRulesTests, OnFeatureNeedsItEnabled) {
	World world;
	EXPECT_TRUE(world.Passes(On("auramar")));
	EXPECT_FALSE(world.Passes(On("test")));
	EXPECT_FALSE(world.Passes(On("frostburgh2010")));
	world.enabledNames.insert("frostburgh2010"); // sent as an event
	EXPECT_TRUE(world.Passes(On("frostburgh2010")));
}

// The 7 gatingOffFeature=nexustower objects are hidden on 1.10.64
TEST(FeatureGatingRulesTests, OffFeatureHidesWhenEnabled) {
	World world;
	EXPECT_FALSE(world.Passes(Off("nexustower")));
	EXPECT_TRUE(world.Passes(Off("test")));
}

TEST(FeatureGatingRulesTests, BothSetFollowTheirVersionOrder) {
	World world;
	Config config;
	// on older than off: the feature came, then went: needs on enabled and off not
	config.onFeature = "olderfeature";
	config.offFeature = "newerfeature";
	EXPECT_FALSE(world.Passes(config));
	world.enabledNames.erase("newerfeature");
	EXPECT_TRUE(world.Passes(config));
	// off older than on: it went, then came back: needs on enabled
	config.onFeature = "newerfeature";
	config.offFeature = "olderfeature";
	EXPECT_FALSE(world.Passes(config));
	world.enabledNames.insert("newerfeature");
	EXPECT_TRUE(world.Passes(config));
	// Either not a feature, or the same version: fails
	config.offFeature = "frostburgh2010";
	EXPECT_FALSE(world.Passes(config));
	config.onFeature = "olderfeature";
	config.offFeature = "samever";
	EXPECT_FALSE(world.Passes(config));
}

// gatingEvents (split on comma, space and newline): any enabled gives gatingEventsOn, none gives its opposite
TEST(FeatureGatingRulesTests, EventsDecideWithEventsOn) {
	World world;
	Config config;
	config.events = "frostburgh2010";
	config.hasEvents = true;
	config.eventsOn = true;
	EXPECT_FALSE(world.Passes(config)); // the 2 frostburgh2010 objects without the event
	world.enabledNames.insert("frostburgh2010");
	EXPECT_TRUE(world.Passes(config));
	config.eventsOn = false;
	EXPECT_FALSE(world.Passes(config));

	config.events = "nothing, other\nauramar";
	config.eventsOn = true;
	EXPECT_TRUE(world.Passes(config));
	config.events = "nothing,other";
	EXPECT_FALSE(world.Passes(config));
	// Checked only after the features passed
	config.onFeature = "test";
	config.eventsOn = false;
	EXPECT_FALSE(world.Passes(config));
}

// Legacy keys: major release 3 without gatingEvents is the "test" feature; otherwise they do nothing
TEST(FeatureGatingRulesTests, LegacyMajorReleaseThreeIsTest) {
	World world;
	Config config;
	config.hasLegacy = true;
	config.majorRelease = 0;
	EXPECT_TRUE(world.Passes(config));
	config.majorRelease = 3;
	EXPECT_FALSE(world.Passes(config));
	config.hasEvents = true;
	EXPECT_TRUE(world.Passes(config));
}

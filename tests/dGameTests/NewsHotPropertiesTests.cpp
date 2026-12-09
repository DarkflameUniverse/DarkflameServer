// The news screen's property list is read once and kept for MAX_AGE; a failing read shows nothing and is tried again.
#include "GameDependencies.h"
#include "NewsHotProperties.h"

#include <gtest/gtest.h>

#include <stdexcept>

namespace {
	NewsHotProperties::Info Entry(const LWOOBJID id) {
		NewsHotProperties::Info info;
		info.propertyId = id;
		return info;
	}
	using Clock = std::chrono::steady_clock;
}

TEST(NewsHotPropertiesTests, TheListIsLoadedOnceWhileItIsFresh) {
	int loads = 0;
	NewsHotProperties::Cache cache([&] {
		++loads;
		return std::vector{ Entry(loads) };
	});
	const auto start = Clock::now();
	EXPECT_EQ(cache.Get(start).at(0).propertyId, 1u);
	EXPECT_EQ(cache.Get(start + std::chrono::seconds(10)).at(0).propertyId, 1u);
	EXPECT_EQ(cache.Get(start + NewsHotProperties::Cache::MAX_AGE).at(0).propertyId, 1u); // exactly as old as allowed
	EXPECT_EQ(loads, 1);
}

TEST(NewsHotPropertiesTests, TheListIsLoadedAgainOnceItIsTooOld) {
	int loads = 0;
	NewsHotProperties::Cache cache([&] {
		++loads;
		return std::vector{ Entry(loads) };
	});
	const auto start = Clock::now();
	cache.Get(start);
	EXPECT_EQ(cache.Get(start + NewsHotProperties::Cache::MAX_AGE + std::chrono::seconds(1)).at(0).propertyId, 2u);
	// the age counts from the last load
	EXPECT_EQ(cache.Get(start + NewsHotProperties::Cache::MAX_AGE + std::chrono::seconds(5)).at(0).propertyId, 2u);
	EXPECT_EQ(loads, 2);
}

// (logs the failure, so it runs with the game's dependencies)
class NewsHotPropertiesFailureTests : public GameDependenciesTest {
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(NewsHotPropertiesFailureTests, AFailedLoadShowsNothingAndIsKeptForTheSameTime) {
	int loads = 0;
	NewsHotProperties::Cache cache([&]() -> std::vector<NewsHotProperties::Info> {
		if (++loads == 1) throw std::runtime_error("database gone");
		return { Entry(7) };
	});
	const auto start = Clock::now();
	EXPECT_TRUE(cache.Get(start).empty());
	EXPECT_TRUE(cache.Get(start + std::chrono::seconds(5)).empty());
	EXPECT_EQ(cache.Get(start + NewsHotProperties::Cache::MAX_AGE + std::chrono::seconds(1)).at(0).propertyId, 7u);
}

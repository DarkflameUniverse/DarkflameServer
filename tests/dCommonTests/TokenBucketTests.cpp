#include <gtest/gtest.h>

#include "TokenBucket.h"

namespace {
	const TokenBucket::Clock::time_point g_Start{};
}

TEST(TokenBucketTests, AllowsABurstOfItsCapacity) {
	TokenBucket bucket(3.0f, 1.0f, g_Start);
	EXPECT_TRUE(bucket.TryTake(g_Start));
	EXPECT_TRUE(bucket.TryTake(g_Start));
	EXPECT_TRUE(bucket.TryTake(g_Start));
	EXPECT_FALSE(bucket.TryTake(g_Start));
	// Refused takes take nothing
	EXPECT_FALSE(bucket.TryTake(g_Start));
}

TEST(TokenBucketTests, RefillsAtItsRate) {
	TokenBucket bucket(2.0f, 4.0f, g_Start);
	EXPECT_TRUE(bucket.TryTake(g_Start));
	EXPECT_TRUE(bucket.TryTake(g_Start));
	EXPECT_FALSE(bucket.TryTake(g_Start));

	// A quarter of a second refills one
	const auto later = g_Start + std::chrono::milliseconds(250);
	EXPECT_TRUE(bucket.TryTake(later));
	EXPECT_FALSE(bucket.TryTake(later));
}

TEST(TokenBucketTests, RefillsNoMoreThanItsCapacity) {
	TokenBucket bucket(2.0f, 100.0f, g_Start);
	EXPECT_TRUE(bucket.TryTake(g_Start));
	EXPECT_FALSE(bucket.IsFull(g_Start));

	const auto later = g_Start + std::chrono::hours(1);
	EXPECT_TRUE(bucket.IsFull(later));
	EXPECT_TRUE(bucket.TryTake(later));
	EXPECT_TRUE(bucket.TryTake(later));
	EXPECT_FALSE(bucket.TryTake(later));
}

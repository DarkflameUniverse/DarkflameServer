#include "GameDependencies.h"

#include "PropertyEntranceComponent.h"
#include "ePropertySortType.h"

#include <gtest/gtest.h>

// The property browser's reply says whether the list it answers was the friends list. Live sent wasFriends 1 on every
// reply to a sort 5 query and 0 on the replies to sort 1 (reputation) and sort 3 (recent).
TEST(PropertyEntranceComponentTests, WasFriendsFollowsTheSortMethod) {
	EXPECT_TRUE(PropertyEntranceComponent::IsFriendsSort(SORT_TYPE_FEATURED));
	EXPECT_TRUE(PropertyEntranceComponent::IsFriendsSort(SORT_TYPE_FRIENDS));
	EXPECT_FALSE(PropertyEntranceComponent::IsFriendsSort(SORT_TYPE_REPUTATION));
	EXPECT_FALSE(PropertyEntranceComponent::IsFriendsSort(SORT_TYPE_RECENT));
}

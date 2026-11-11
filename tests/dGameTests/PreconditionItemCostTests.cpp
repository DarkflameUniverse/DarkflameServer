#include "Preconditions.h"

#include <map>

#include <gtest/gtest.h>

// The items a quickbuild's HasItem precondition takes when the build starts
// (the FV Stone Warrior pedestal: precondition 99, 5 of LOT 6194).

namespace {
	std::function<uint32_t(LOT)> Holding(const std::map<LOT, uint32_t>& inventory) {
		return [inventory](const LOT lot) {
			const auto it = inventory.find(lot);
			return it == inventory.end() ? 0u : it->second;
		};
	}
}

TEST(PreconditionItemCostTests, TakesTheCountOfTheHeldLot) {
	EXPECT_EQ(Precondition::PickItemCost({ 6194 }, 5, Holding({ { 6194, 7 } })), (ItemCost{ 6194, 5 }));
	EXPECT_EQ(Precondition::PickItemCost({ 6194 }, 5, Holding({ { 6194, 5 } })), (ItemCost{ 6194, 5 }));
}

TEST(PreconditionItemCostTests, NotEnoughTakesNothing) {
	EXPECT_FALSE(Precondition::PickItemCost({ 6194 }, 5, Holding({ { 6194, 4 } })));
	EXPECT_FALSE(Precondition::PickItemCost({ 6194 }, 5, Holding({})));
}

// A precondition that lists several LOTs is met by any of them: the first one held is taken
TEST(PreconditionItemCostTests, TakesTheFirstHeldOfSeveralLots) {
	EXPECT_EQ(Precondition::PickItemCost({ 100, 200, 300 }, 2, Holding({ { 100, 1 }, { 200, 2 }, { 300, 9 } })), (ItemCost{ 200, 2 }));
}

// Precondition 3 (DoesNotHaveItem, LOT 2633, count 1) is met while the player holds none of the item: the client
// negates the HasItem count check for it
TEST(PreconditionItemCostTests, DoesNotHaveItemIsTheOppositeOfHasItem) {
	EXPECT_TRUE(Precondition::ItemCountPasses(PreconditionType::DoesNotHaveItem, 0, 1));
	EXPECT_FALSE(Precondition::ItemCountPasses(PreconditionType::DoesNotHaveItem, 1, 1));
	EXPECT_FALSE(Precondition::ItemCountPasses(PreconditionType::DoesNotHaveItem, 3, 1));
	EXPECT_TRUE(Precondition::ItemCountPasses(PreconditionType::DoesNotHaveItem, 4, 5));

	EXPECT_FALSE(Precondition::ItemCountPasses(PreconditionType::HasItem, 0, 1));
	EXPECT_TRUE(Precondition::ItemCountPasses(PreconditionType::HasItem, 1, 1));
	EXPECT_FALSE(Precondition::ItemCountPasses(PreconditionType::HasItem, 4, 5));
}

// The client's list checks stop at the first value that meets them; the "not" types negate that, so every value
// has to pass. Precondition 66 (DoesNotHaveFaction "1,33") fails for a player of faction 1.
TEST(PreconditionItemCostTests, NotTypesNeedEveryValue) {
	for (const auto type : { PreconditionType::ItemNotEquipped, PreconditionType::DoesNotHaveItem, PreconditionType::DoesNotHaveFaction,
		PreconditionType::DoesNotHaveRacingLicence, PreconditionType::DoesNotHaveFlag }) {
		EXPECT_FALSE(Precondition::MetByAnyValue(type)) << static_cast<int>(type);
	}
	for (const auto type : { PreconditionType::ItemEquipped, PreconditionType::HasItem, PreconditionType::HasAchievement,
		PreconditionType::MissionAvailable, PreconditionType::OnMission, PreconditionType::MissionComplete, PreconditionType::HasFlag,
		PreconditionType::HasFaction, PreconditionType::HasRacingLicence, PreconditionType::MissionActive, PreconditionType::HasLevel }) {
		EXPECT_TRUE(Precondition::MetByAnyValue(type)) << static_cast<int>(type);
	}
}

// LWOPreconditionComponent::msgCheckAllPreconditions splits a list at ",;:" into groups that all have to pass, and a
// group at "|" into alternatives
TEST(PreconditionItemCostTests, ListIsGroupsOfAlternatives) {
	using Groups = std::vector<std::vector<uint32_t>>;
	EXPECT_EQ(PreconditionExpression::Parse(""), Groups{});
	EXPECT_EQ(PreconditionExpression::Parse("99"), (Groups{ { 99 } }));
	EXPECT_EQ(PreconditionExpression::Parse("62|26"), (Groups{ { 62, 26 } }));
	EXPECT_EQ(PreconditionExpression::Parse("110|26|62"), (Groups{ { 110, 26, 62 } }));
	EXPECT_EQ(PreconditionExpression::Parse("228;62|26"), (Groups{ { 228 }, { 62, 26 } }));
	// An item's "248;290|340;338": the last one is asked whatever the middle group says
	EXPECT_EQ(PreconditionExpression::Parse("248;290|340;338"), (Groups{ { 248 }, { 290, 340 }, { 338 } }));
	EXPECT_EQ(PreconditionExpression::Parse("1,2:3 ; 4"), (Groups{ { 1 }, { 2 }, { 3 }, { 4 } }));
	EXPECT_EQ(PreconditionExpression::Parse(";5;"), (Groups{ { 5 } }));
}

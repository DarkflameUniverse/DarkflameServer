#include <gtest/gtest.h>

#include "BaseCombatAIComponent.h"

using Radii = BaseCombatAIComponent::Radii;

// Rows 106 (aggro 180, tethers 45): the tethers grow to the aggro radius
TEST(BaseCombatAIRadii, TethersAreNeverSmallerThanTheAggroRadius) {
	const auto radii = BaseCombatAIComponent::ResolveTemplateRadii({ 25.0f, 100.0f, 25.0f }, 180.0f, 45.0f, 45.0f);
	EXPECT_EQ(radii.aggro, 180.0f);
	EXPECT_EQ(radii.hardTether, 180.0f);
	EXPECT_EQ(radii.softTether, 180.0f);
}

// Row 173 (aggro 90, hard 200, soft 25): only the soft tether grows
TEST(BaseCombatAIRadii, SoftTetherGrowsAlone) {
	const auto radii = BaseCombatAIComponent::ResolveTemplateRadii({ 25.0f, 100.0f, 25.0f }, 90.0f, 200.0f, 25.0f);
	EXPECT_EQ(radii.hardTether, 200.0f);
	EXPECT_EQ(radii.softTether, 90.0f);
}

TEST(BaseCombatAIRadii, NegativeValuesKeepTheCurrentOnes) {
	const auto radii = BaseCombatAIComponent::ResolveTemplateRadii({ 25.0f, 100.0f, 25.0f }, -1.0f, std::nullopt, std::nullopt);
	EXPECT_EQ(radii.aggro, 25.0f);
	EXPECT_EQ(radii.hardTether, 100.0f);
	EXPECT_EQ(radii.softTether, 100.0f); // no soft tether: the hard one
}

// A NULL aggroRadius (36 rows, e.g. 8 and 61) is 0 as the client reads it; a level config radius still applies
TEST(BaseCombatAIRadii, NullAggroRadiusIsZeroUnlessTheLevelConfigSetsOne) {
	auto radii = BaseCombatAIComponent::ResolveTemplateRadii({ 25.0f, 100.0f, 25.0f }, std::nullopt, 50.0f, 40.0f);
	EXPECT_EQ(radii.aggro, 0.0f);
	EXPECT_EQ(radii.hardTether, 50.0f);
	EXPECT_EQ(radii.softTether, 40.0f);

	radii = BaseCombatAIComponent::ResolveConfigRadii(radii, std::nullopt, std::nullopt, 19.0f);
	EXPECT_EQ(radii.aggro, 19.0f);
}

// QbSpawner's enemies: aggroRadius 70, softtetherRadius 80, tetherRadius 90
TEST(BaseCombatAIRadii, LevelConfigReplacesTheRow) {
	const Radii row{ 30.0f, 50.0f, 40.0f };
	auto radii = BaseCombatAIComponent::ResolveConfigRadii(row, 90.0f, 80.0f, 70.0f);
	EXPECT_EQ(radii.aggro, 70.0f);
	EXPECT_EQ(radii.hardTether, 90.0f);
	EXPECT_EQ(radii.softTether, 80.0f);

	radii = BaseCombatAIComponent::ResolveConfigRadii(row, 90.0f, std::nullopt, std::nullopt);
	EXPECT_EQ(radii.hardTether, 90.0f);
	EXPECT_EQ(radii.softTether, 90.0f); // tetherRadius sets both
	EXPECT_EQ(radii.aggro, 30.0f);

	radii = BaseCombatAIComponent::ResolveConfigRadii(row, std::nullopt, std::nullopt, std::nullopt);
	EXPECT_EQ(radii.hardTether, 50.0f);
	EXPECT_EQ(radii.softTether, 40.0f);
}

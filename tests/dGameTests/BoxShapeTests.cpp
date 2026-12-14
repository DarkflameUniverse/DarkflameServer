// A box volume moves and turns as often as its object does
#include <gtest/gtest.h>

#include "dpCollisionChecks.h"
#include "dpEntity.h"
#include "dpShapeBox.h"
#include "NiPoint3.h"
#include "NiQuaternion.h"

#include <memory>

namespace {
	const dpShapeBox& Box(const dpEntity& entity) { return *static_cast<const dpShapeBox*>(entity.GetShape()); }
}

// The box's origin is the middle of its bottom face; each move puts it at the new position, not added to the old one
TEST(BoxShapeTests, MovesEveryTime) {
	dpEntity box(1, 2.0f, 4.0f, 6.0f);
	EXPECT_EQ(Box(box).SquaredDistanceTo({ 0.0f, 1.0f, 0.0f }), 0.0f);

	box.SetPosition({ 10.0f, 0.0f, 0.0f });
	EXPECT_EQ(Box(box).SquaredDistanceTo({ 10.0f, 3.9f, 2.9f }), 0.0f);
	EXPECT_GT(Box(box).SquaredDistanceTo({ 0.0f, 1.0f, 0.0f }), 0.0f);

	box.SetPosition({ -20.0f, 5.0f, 0.0f });
	EXPECT_EQ(Box(box).SquaredDistanceTo({ -20.0f, 6.0f, 0.0f }), 0.0f);
	EXPECT_GT(Box(box).SquaredDistanceTo({ 10.0f, 1.0f, 0.0f }), 0.0f);
	EXPECT_GT(Box(box).SquaredDistanceTo({ -20.0f, 4.9f, 0.0f }), 0.0f); // below its base
	EXPECT_FLOAT_EQ(Box(box).m_MinX, -21.0f);
	EXPECT_FLOAT_EQ(Box(box).m_MaxX, -19.0f);
	EXPECT_FLOAT_EQ(Box(box).m_MinY, 5.0f);
	EXPECT_FLOAT_EQ(Box(box).m_MaxY, 9.0f);
	EXPECT_FLOAT_EQ(Box(box).m_MinZ, -3.0f);
	EXPECT_FLOAT_EQ(Box(box).m_MaxZ, 3.0f);
	ASSERT_EQ(Box(box).GetVertices().size(), 8u);
	for (const auto& vert : Box(box).GetVertices()) EXPECT_EQ(Box(box).SquaredDistanceTo(vert), 0.0f);
}

// A turn keeps the box where it is, and a later turn replaces the earlier one
TEST(BoxShapeTests, TurnsAroundItsOrigin) {
	dpEntity box(1, 2.0f, 2.0f, 10.0f); // long along its own z
	box.SetPosition({ 100.0f, 0.0f, 0.0f });
	EXPECT_EQ(Box(box).SquaredDistanceTo({ 100.0f, 1.0f, 4.5f }), 0.0f);

	const auto quarter = NiQuaternion(0.70710678f, 0.0f, 0.70710678f, 0.0f); // 90 degrees about y
	box.SetRotation(quarter);
	EXPECT_EQ(Box(box).SquaredDistanceTo({ 104.5f, 1.0f, 0.0f }), 0.0f);
	EXPECT_GT(Box(box).SquaredDistanceTo({ 100.0f, 1.0f, 4.5f }), 0.0f);

	box.SetRotation(QuatUtils::IDENTITY);
	EXPECT_EQ(Box(box).SquaredDistanceTo({ 100.0f, 1.0f, 4.5f }), 0.0f);

	// Moved after a turn: still turned
	box.SetRotation(quarter);
	box.SetPosition({ 0.0f, 0.0f, 50.0f });
	EXPECT_EQ(Box(box).SquaredDistanceTo({ 4.5f, 1.0f, 50.0f }), 0.0f);
}

// A sphere touches a moved box where the box is now, not where it was made
TEST(BoxShapeTests, CollisionFollowsTheMove) {
	dpEntity box(1, 4.0f, 4.0f, 4.0f);
	box.SetPosition({ 0.0f, 0.0f, 0.0f });
	dpEntity sphere(2, 1.0f, false);
	sphere.SetPosition({ 0.0f, 1.0f, 0.0f });
	EXPECT_TRUE(box.GetShape()->IsColliding(sphere.GetShape()));

	box.SetPosition({ 0.0f, 0.0f, -100.0f });
	EXPECT_FALSE(box.GetShape()->IsColliding(sphere.GetShape()));
	sphere.SetPosition({ 0.0f, 1.0f, -101.0f });
	EXPECT_TRUE(box.GetShape()->IsColliding(sphere.GetShape()));
}

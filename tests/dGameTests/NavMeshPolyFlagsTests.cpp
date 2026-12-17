// Doors, gates and quick builds close and open navmesh polygons: the server's paths and crowd keep off closed ones
#include <gtest/gtest.h>

#include "NavMeshTestUtils.h"
#include "NiPoint3.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace {
	// The strip: five polygons 10 long along x, 10 wide, at y = 0; the door stands across the middle one (x 20 to 30)
	const NiPoint3 START{ 5.0f, 0.0f, 0.0f };
	const NiPoint3 END{ 45.0f, 0.0f, 0.0f };
	constexpr float DOOR_START_X = 20.0f;

	// A door 1 thick and 4 tall across the strip at x = 25, standing on the floor
	dNavFootprint Door() {
		dNavFootprint door;
		door.center = NiPoint3(25.0f, 2.0f, 0.0f);
		door.halfExtents = NiPoint3(0.5f, 2.0f, 5.0f);
		return door;
	}

	// A bridge under the middle polygon: 5 deep under the floor, its top the floor (the shipped mesh has its deck)
	dNavFootprint Bridge() {
		dNavFootprint bridge;
		bridge.center = NiPoint3(25.0f, -2.5f, 0.0f);
		bridge.halfExtents = NiPoint3(5.0f, 2.5f, 5.0f);
		return bridge;
	}

	void Step(dNavMesh& navMesh, const float seconds) {
		for (float time = 0.0f; time < seconds; time += 0.05f) navMesh.UpdateCrowd(0.05f);
	}

	dNavAgentParams Params() {
		dNavAgentParams params;
		params.radius = 0.5f;
		params.height = 2.0f;
		params.maxSpeed = 8.0f;
		params.maxAcceleration = 64.0f;
		return params;
	}

	std::vector<dNavPolyRef> Polys(const dNavMesh& navMesh, const std::vector<float>& xs) {
		std::vector<dNavPolyRef> polys;
		for (const auto x : xs) polys.push_back(navMesh.FindPoly(NiPoint3(x, 0.0f, 0.0f)));
		return polys;
	}
}

TEST(NavMeshPolyFlagsTests, EveryPolygonStartsWalkable) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh(5, 10.0f, 10.0f, false);
	ASSERT_TRUE(navMesh->IsNavmeshLoaded());
	for (const auto poly : Polys(*navMesh, { 5.0f, 15.0f, 25.0f, 35.0f, 45.0f })) {
		ASSERT_NE(poly, 0u);
		EXPECT_EQ(navMesh->GetPolyFlags(poly), dNavPolyFlags::WALK);
		EXPECT_TRUE(navMesh->IsPolyOpen(poly));
	}
}

TEST(NavMeshPolyFlagsTests, TheDoorBlocksThePolygonItStandsAcross) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh(5, 10.0f, 10.0f, false);
	const std::array shapes{ Door() };
	const auto found = navMesh->FindFootprintPolys(shapes);
	ASSERT_EQ(found.blocked.size(), 1u);
	EXPECT_EQ(found.blocked[0], navMesh->FindPoly(NiPoint3(25.0f, 0.0f, 0.0f)));
	EXPECT_TRUE(found.surface.empty());
}

TEST(NavMeshPolyFlagsTests, ABridgeHoldsUpTheDeckAboveIt) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh(5, 10.0f, 10.0f, false);
	const std::array shapes{ Bridge() };
	const auto found = navMesh->FindFootprintPolys(shapes);
	EXPECT_TRUE(found.blocked.empty());
	ASSERT_EQ(found.surface.size(), 1u);
	EXPECT_EQ(found.surface[0], navMesh->FindPoly(NiPoint3(25.0f, 0.0f, 0.0f)));
}

TEST(NavMeshPolyFlagsTests, LowAndHighObjectsChangeNothing) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh(5, 10.0f, 10.0f, false);
	// A mat no higher than a step: walked over
	dNavFootprint mat = Door();
	mat.center.y = 0.3f;
	mat.halfExtents.y = 0.3f;
	// A sign hanging 3 above the floor: walked under
	dNavFootprint sign = Door();
	sign.center.y = 4.0f;
	sign.halfExtents.y = 1.0f;
	// A post beside the strip
	dNavFootprint post = Door();
	post.center = NiPoint3(25.0f, 2.0f, 9.0f);
	post.halfExtents = NiPoint3(0.5f, 2.0f, 0.5f);
	for (const auto& shape : { mat, sign, post }) {
		const std::array shapes{ shape };
		const auto found = navMesh->FindFootprintPolys(shapes);
		EXPECT_TRUE(found.blocked.empty());
		EXPECT_TRUE(found.surface.empty());
	}
}

TEST(NavMeshPolyFlagsTests, TurnedBoxesAndCylindersFindTheirPolygons) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh(5, 10.0f, 10.0f, false);
	// The door turned a quarter round: 10 along x and 1 across z still covers the middle polygon's middle
	dNavFootprint turned = Door();
	turned.halfExtents = NiPoint3(5.0f, 2.0f, 0.5f);
	turned.yaw = 3.14159265f / 2.0f;
	dNavFootprint pillar;
	pillar.shape = dNavFootprint::eShape::CYLINDER;
	pillar.center = NiPoint3(35.0f, 0.0f, 0.0f);
	pillar.radius = 2.0f;
	pillar.height = 6.0f;
	const std::array shapes{ turned, pillar };
	const auto found = navMesh->FindFootprintPolys(shapes);
	const auto expected = Polys(*navMesh, { 25.0f, 35.0f });
	ASSERT_EQ(found.blocked.size(), 2u);
	EXPECT_NE(std::find(found.blocked.begin(), found.blocked.end(), expected[0]), found.blocked.end());
	EXPECT_NE(std::find(found.blocked.begin(), found.blocked.end(), expected[1]), found.blocked.end());
}

TEST(NavMeshPolyFlagsTests, BlockersAreCountedPerPolygon) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh(5, 10.0f, 10.0f, false);
	const auto polys = Polys(*navMesh, { 25.0f });
	navMesh->AddPolyBlocker(polys);
	EXPECT_EQ(navMesh->GetPolyFlags(polys[0]), dNavPolyFlags::WALK | dNavPolyFlags::BLOCKED);
	EXPECT_FALSE(navMesh->IsPolyOpen(polys[0]));
	// A second door on the same polygon: it stays closed until both open
	navMesh->AddPolyBlocker(polys);
	navMesh->RemovePolyBlocker(polys);
	EXPECT_FALSE(navMesh->IsPolyOpen(polys[0]));
	navMesh->RemovePolyBlocker(polys);
	EXPECT_EQ(navMesh->GetPolyFlags(polys[0]), dNavPolyFlags::WALK);
	// Opening one that isn't closed changes nothing
	navMesh->RemovePolyBlocker(polys);
	EXPECT_EQ(navMesh->GetPolyFlags(polys[0]), dNavPolyFlags::WALK);
}

TEST(NavMeshPolyFlagsTests, ASurfaceIsOpenOnlyWhileSupported) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh(5, 10.0f, 10.0f, false);
	const auto polys = Polys(*navMesh, { 25.0f });
	navMesh->AddPolySurface(polys);
	EXPECT_EQ(navMesh->GetPolyFlags(polys[0]), dNavPolyFlags::WALK | dNavPolyFlags::UNSUPPORTED);
	navMesh->AddPolySupport(polys);
	EXPECT_EQ(navMesh->GetPolyFlags(polys[0]), dNavPolyFlags::WALK);
	// Built, then a door closes on it too
	navMesh->AddPolyBlocker(polys);
	EXPECT_EQ(navMesh->GetPolyFlags(polys[0]), dNavPolyFlags::WALK | dNavPolyFlags::BLOCKED);
	navMesh->RemovePolyBlocker(polys);
	navMesh->RemovePolySupport(polys);
	EXPECT_EQ(navMesh->GetPolyFlags(polys[0]), dNavPolyFlags::WALK | dNavPolyFlags::UNSUPPORTED);
	navMesh->RemovePolySurface(polys);
	EXPECT_EQ(navMesh->GetPolyFlags(polys[0]), dNavPolyFlags::WALK);
}

TEST(NavMeshPolyFlagsTests, NoPathThroughAClosedDoor) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh(5, 10.0f, 10.0f, false);
	const std::array shapes{ Door() };
	const auto door = navMesh->FindFootprintPolys(shapes).blocked;
	ASSERT_EQ(door.size(), 1u);

	auto path = navMesh->GetPath(START, END);
	ASSERT_FALSE(path.empty());
	EXPECT_NEAR(path.back().x, END.x, 0.01f);

	navMesh->AddPolyBlocker(door);
	path = navMesh->GetPath(START, END);
	ASSERT_FALSE(path.empty());
	// The best it can do: up to the door, on this side
	EXPECT_LE(path.back().x, DOOR_START_X + 0.01f);
	for (const auto& point : path) EXPECT_LE(point.x, DOOR_START_X + 0.01f);

	// Open again
	navMesh->RemovePolyBlocker(door);
	path = navMesh->GetPath(START, END);
	ASSERT_FALSE(path.empty());
	EXPECT_NEAR(path.back().x, END.x, 0.01f);
}

TEST(NavMeshPolyFlagsTests, NoPathOverAnUnbuiltBridge) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh(5, 10.0f, 10.0f, false);
	const std::array shapes{ Bridge() };
	const auto deck = navMesh->FindFootprintPolys(shapes).surface;
	ASSERT_EQ(deck.size(), 1u);
	navMesh->AddPolySurface(deck);
	auto path = navMesh->GetPath(START, END);
	ASSERT_FALSE(path.empty());
	EXPECT_LE(path.back().x, DOOR_START_X + 0.01f);

	// Built
	navMesh->AddPolySupport(deck);
	path = navMesh->GetPath(START, END);
	ASSERT_FALSE(path.empty());
	EXPECT_NEAR(path.back().x, END.x, 0.01f);
}

TEST(NavMeshPolyFlagsTests, NoHeightOrNearestPointOnAClosedPolygon) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh(5, 10.0f, 10.0f, false);
	const auto polys = Polys(*navMesh, { 25.0f });
	navMesh->AddPolyBlocker(polys);
	// The nearest open point is on the next polygon
	const auto nearest = navMesh->NearestPoint(NiPoint3(25.0f, 0.0f, 0.0f));
	EXPECT_TRUE(nearest.x <= DOOR_START_X + 0.01f || nearest.x >= 29.99f);
}

TEST(NavMeshPolyFlagsTests, TheCrowdDoesNotWalkThroughAClosedDoor) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh();
	ASSERT_TRUE(navMesh->HasCrowd());
	const std::array shapes{ Door() };
	const auto door = navMesh->FindFootprintPolys(shapes).blocked;
	navMesh->AddPolyBlocker(door);

	const auto agent = navMesh->AddAgent(START, Params());
	ASSERT_GE(agent, 0);
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, END));
	Step(*navMesh, 10.0f);
	EXPECT_LE(navMesh->GetAgentPosition(agent).x, DOOR_START_X + 0.01f);

	// Opened: the same target is reached
	navMesh->RemovePolyBlocker(door);
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, END));
	Step(*navMesh, 10.0f);
	EXPECT_NEAR(navMesh->GetAgentPosition(agent).x, END.x, 0.5f);
}

TEST(NavMeshPolyFlagsTests, TheCrowdStopsAtADoorThatClosesOnTheWay) {
	auto navMesh = NavMeshTestUtils::MakeStripNavMesh();
	const auto agent = navMesh->AddAgent(START, Params());
	ASSERT_GE(agent, 0);
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, END));
	Step(*navMesh, 0.5f);
	ASSERT_LT(navMesh->GetAgentPosition(agent).x, DOOR_START_X);

	const std::array shapes{ Door() };
	navMesh->AddPolyBlocker(navMesh->FindFootprintPolys(shapes).blocked);
	Step(*navMesh, 10.0f);
	EXPECT_LE(navMesh->GetAgentPosition(agent).x, DOOR_START_X + 0.01f);
}

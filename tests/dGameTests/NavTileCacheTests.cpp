#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "DestroyableComponent.h"
#include "dNavFootprints.h"
#include "dNavMesh.h"
#include "dpWorld.h"
#include "Entity.h"
#include "ControllablePhysicsComponent.h"
#include "NavMeshTestUtils.h"
#include "PhysicsFootprints.h"
#include "NavTileCacheTestUtils.h"
#include "SimplePhysicsComponent.h"
#include "TestTempDir.h"
#include "sqlite3.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>

namespace {
	constexpr uint32_t ZONE = 4321;
	constexpr float NAV_PI = 3.14159265358979f;

	// A tile cache navmesh of the flat test zone, loaded from a .tcbin as the server does
	std::unique_ptr<dNavMesh> LoadFlatTileCache(const TestTempDir& dir) {
		NavTileCacheTestUtils::WriteSet(NavTileCacheTestUtils::BuildFlatSet(), dir.Path() / (std::to_string(ZONE) + ".tcbin"));
		return std::make_unique<dNavMesh>(ZONE, dir.Path(), dNavMesh::eTileCacheMode::WHEN_PRESENT);
	}

	// How far the path strays from the straight line z = 0
	float MaxAbsZ(const std::vector<NiPoint3>& path) {
		float maxZ = 0.0f;
		for (const auto& point : path) maxZ = std::max(maxZ, std::abs(point.z));
		return maxZ;
	}

	// Whether the navmesh has walkable ground right at the point
	bool IsWalkable(const dNavMesh& navMesh, const NiPoint3& point) {
		const auto nearest = navMesh.NearestPoint(point, 2.0f);
		return std::abs(nearest.x - point.x) < 0.05f && std::abs(nearest.z - point.z) < 0.05f;
	}

	dNavFootprint Box(const NiPoint3& center, const NiPoint3& halfExtents, const float yaw) {
		dNavFootprint footprint;
		footprint.center = center;
		footprint.halfExtents = halfExtents;
		footprint.yaw = yaw;
		return footprint;
	}

	dNavFootprint Cylinder(const NiPoint3& bottomCenter, const float radius, const float height) {
		dNavFootprint footprint;
		footprint.shape = dNavFootprint::eShape::CYLINDER;
		footprint.center = bottomCenter;
		footprint.radius = radius;
		footprint.height = height;
		return footprint;
	}

	// One shape as the span AddObstacle takes
	std::vector<dNavFootprint> One(const dNavFootprint& footprint) { return { footprint }; }

	// A wall across the straight path from x -10 to 10: 2 wide, 16 long (z -8 to 8)
	const auto WALL = Box(NiPoint3{ 0.0f, 1.0f, 0.0f }, NiPoint3{ 1.0f, 1.0f, 8.0f }, 0.0f);
}

// Loading logs: these tests have the server's logger
class NavLoggingTest : public ::testing::Test {
protected:
	void SetUp() override {
		if (!Game::logger) {
			Game::logger = new Logger("./testing.log", false, false);
			m_OwnsLogger = true;
		}
	}
	void TearDown() override {
		if (!m_OwnsLogger) return;
		delete Game::logger;
		Game::logger = nullptr;
	}
	bool m_OwnsLogger = false;
};
class NavTileCacheTest : public NavLoggingTest {};
class NavFootprintsTest : public NavLoggingTest {};
class NavTileCacheRealZonesTest : public NavLoggingTest {};

TEST_F(NavTileCacheTest, LoadsTheTileCacheSet) {
	TestTempDir dir("tilecache");
	const auto set = NavTileCacheTestUtils::BuildFlatSet();
	ASSERT_FALSE(set.layers.empty());
	auto navMesh = LoadFlatTileCache(dir);
	ASSERT_TRUE(navMesh->IsNavmeshLoaded());
	ASSERT_TRUE(navMesh->HasTileCache());
	EXPECT_EQ(navMesh->GetLoadStats().layers, static_cast<int32_t>(set.layers.size()));
	ASSERT_NE(navMesh->GetTileCacheParams(), nullptr);
	EXPECT_FLOAT_EQ(navMesh->GetTileCacheParams()->walkableRadius, NavTileCacheTestUtils::AGENT_RADIUS);

	// Every tile is built: a straight path across the zone
	const auto path = navMesh->GetPath(NiPoint3{ -20.0f, 0.0f, 0.0f }, NiPoint3{ 20.0f, 0.0f, 0.0f });
	ASSERT_GE(path.size(), 2u);
	EXPECT_NEAR(path.back().x, 20.0f, 0.1f);
	EXPECT_LT(MaxAbsZ(path), 0.1f);
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ 0.0f, 0.0f, 0.0f }));
}

TEST_F(NavTileCacheTest, ABrokenSetFallsBackToThePlainNavMesh) {
	TestTempDir dir("tilecache");
	{
		std::ofstream file(dir.Path() / (std::to_string(ZONE) + ".tcbin"), std::ios::binary);
		file << "not a tile cache";
	}
	auto* const flat = NavMeshTestUtils::MakeFlatMesh(10.0f);
	NavTileCacheTestUtils::WritePlainNavMesh(*flat, dir.Path() / (std::to_string(ZONE) + ".bin"));
	dtFreeNavMesh(flat);
	dNavMesh navMesh(ZONE, dir.Path(), dNavMesh::eTileCacheMode::WHEN_PRESENT);
	EXPECT_TRUE(navMesh.IsNavmeshLoaded());
	EXPECT_FALSE(navMesh.HasTileCache());
}

TEST_F(NavTileCacheTest, WithoutATcbinThePlainBinIsLoaded) {
	TestTempDir dir("tilecache");
	auto* const flat = NavMeshTestUtils::MakeFlatMesh(10.0f);
	NavTileCacheTestUtils::WritePlainNavMesh(*flat, dir.Path() / (std::to_string(ZONE) + ".bin"));
	dtFreeNavMesh(flat);

	dNavMesh navMesh(ZONE, dir.Path(), dNavMesh::eTileCacheMode::WHEN_PRESENT);
	ASSERT_TRUE(navMesh.IsNavmeshLoaded());
	EXPECT_FALSE(navMesh.HasTileCache());
	EXPECT_EQ(navMesh.GetTileCacheParams(), nullptr);
	// The plain mesh's paths as before; obstacles do nothing
	EXPECT_EQ(navMesh.GetPath(NiPoint3{ -5.0f, 0.0f, 0.0f }, NiPoint3{ 5.0f, 0.0f, 0.0f }).size(), 2u);
	EXPECT_EQ(navMesh.AddObstacle(One(WALL)), 0u);
	EXPECT_EQ(navMesh.GetObstacleCount(), 0u);
	EXPECT_TRUE(navMesh.UpdateTileCache());

	// navmesh_obstacles 0: the .bin even with a .tcbin there
	NavTileCacheTestUtils::WriteSet(NavTileCacheTestUtils::BuildFlatSet(), dir.Path() / (std::to_string(ZONE) + ".tcbin"));
	dNavMesh off(ZONE, dir.Path(), dNavMesh::eTileCacheMode::OFF);
	EXPECT_TRUE(off.IsNavmeshLoaded());
	EXPECT_FALSE(off.HasTileCache());
	dNavMesh on(ZONE, dir.Path(), dNavMesh::eTileCacheMode::WHEN_PRESENT);
	EXPECT_TRUE(on.HasTileCache());
}

TEST_F(NavTileCacheTest, ABoxObstacleCutsTheNavMeshUntilRemoved) {
	TestTempDir dir("tilecache");
	auto navMesh = LoadFlatTileCache(dir);
	ASSERT_TRUE(navMesh->HasTileCache());
	const NiPoint3 start{ -10.0f, 0.0f, 0.0f };
	const NiPoint3 end{ 10.0f, 0.0f, 0.0f };

	const auto handle = navMesh->AddObstacle(One(WALL));
	ASSERT_NE(handle, 0u);
	EXPECT_EQ(navMesh->GetObstacleCount(), 1u);
	// Nothing changes until the tile cache is updated
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ 0.0f, 0.0f, 0.0f }));
	navMesh->FlushTileCache();

	// The wall's ground and the agent radius round it are cut; beyond, the ground is still there
	EXPECT_FALSE(IsWalkable(*navMesh, NiPoint3{ 0.0f, 0.0f, 0.0f }));
	EXPECT_FALSE(IsWalkable(*navMesh, NiPoint3{ 1.4f, 0.0f, 7.0f }));
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ 3.0f, 0.0f, 0.0f }));
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ 0.0f, 0.0f, 10.0f }));
	// The path goes round its end
	const auto around = navMesh->GetPath(start, end);
	ASSERT_GE(around.size(), 3u);
	EXPECT_NEAR(around.back().x, end.x, 0.1f);
	EXPECT_GT(MaxAbsZ(around), 8.0f);

	navMesh->RemoveObstacle(handle);
	EXPECT_EQ(navMesh->GetObstacleCount(), 0u);
	navMesh->FlushTileCache();
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ 0.0f, 0.0f, 0.0f }));
	const auto through = navMesh->GetPath(start, end);
	EXPECT_EQ(through.size(), 2u);
	EXPECT_LT(MaxAbsZ(through), 0.1f);

	// Removing again, or an unknown handle, does nothing
	navMesh->RemoveObstacle(handle);
	navMesh->RemoveObstacle(0);
	EXPECT_TRUE(navMesh->UpdateTileCache());
}

TEST_F(NavTileCacheTest, ACylinderObstacleCutsAndATurnedBoxFollowsItsYaw) {
	TestTempDir dir("tilecache");
	auto navMesh = LoadFlatTileCache(dir);
	const auto cylinder = navMesh->AddObstacle(One(Cylinder(NiPoint3{ -10.0f, 0.0f, -10.0f }, 2.0f, 2.0f)));
	// The wall turned a quarter: its long side now along x
	const auto turned = navMesh->AddObstacle(One(Box(NiPoint3{ 8.0f, 1.0f, 8.0f }, NiPoint3{ 1.0f, 1.0f, 5.0f }, NAV_PI / 2.0f)));
	navMesh->FlushTileCache();
	EXPECT_FALSE(IsWalkable(*navMesh, NiPoint3{ -10.0f, 0.0f, -10.0f }));
	EXPECT_FALSE(IsWalkable(*navMesh, NiPoint3{ -8.0f, 0.0f, -10.0f }));
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ -10.0f, 0.0f, -6.0f }));
	EXPECT_FALSE(IsWalkable(*navMesh, NiPoint3{ 12.0f, 0.0f, 8.0f }));
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ 8.0f, 0.0f, 12.0f }));

	navMesh->RemoveObstacle(cylinder);
	navMesh->RemoveObstacle(turned);
	navMesh->FlushTileCache();
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ -10.0f, 0.0f, -10.0f }));
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ 12.0f, 0.0f, 8.0f }));
}

TEST_F(NavTileCacheTest, AnObstacleOverManyTilesIsSplit) {
	TestTempDir dir("tilecache");
	auto navMesh = LoadFlatTileCache(dir);
	// 30 long: its bounds cover far more than the 8 tiles one tile cache obstacle can touch
	const auto handle = navMesh->AddObstacle(One(Box(NiPoint3{ 0.0f, 1.0f, 0.0f }, NiPoint3{ 15.0f, 1.0f, 1.0f }, 0.0f)));
	ASSERT_NE(handle, 0u);
	EXPECT_GT(navMesh->GetObstaclePieceCount(handle), 1u);
	navMesh->FlushTileCache();
	for (const float x : { -14.0f, -7.0f, 0.0f, 7.0f, 14.0f }) EXPECT_FALSE(IsWalkable(*navMesh, NiPoint3{ x, 0.0f, 0.0f })) << x;
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ 0.0f, 0.0f, 4.0f }));
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ 18.0f, 0.0f, 0.0f }));

	navMesh->RemoveObstacle(handle);
	navMesh->FlushTileCache();
	for (const float x : { -14.0f, 0.0f, 14.0f }) EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ x, 0.0f, 0.0f })) << x;
}

TEST_F(NavTileCacheTest, ManyObstaclesAreHandedOverInBatches) {
	TestTempDir dir("tilecache");
	auto navMesh = LoadFlatTileCache(dir);
	// More than the tile cache takes in one update (64)
	std::vector<uint32_t> handles;
	for (int32_t i = 0; i < 100; i++) {
		const float x = -20.0f + (i % 10) * 4.4f;
		const float z = -20.0f + (i / 10) * 4.4f;
		handles.push_back(navMesh->AddObstacle(One(Cylinder(NiPoint3{ x, 0.0f, z }, 0.3f, 1.0f))));
	}
	EXPECT_FALSE(navMesh->UpdateTileCache(4));
	navMesh->FlushTileCache();
	for (int32_t i = 0; i < 100; i++) {
		EXPECT_FALSE(IsWalkable(*navMesh, NiPoint3{ -20.0f + (i % 10) * 4.4f, 0.0f, -20.0f + (i / 10) * 4.4f })) << i;
	}
	for (const auto handle : handles) navMesh->RemoveObstacle(handle);
	navMesh->FlushTileCache();
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ -20.0f, 0.0f, -20.0f }));
}

TEST_F(NavTileCacheTest, AnObstacleRemovedBeforeItWasBuiltLeavesNothing) {
	TestTempDir dir("tilecache");
	auto navMesh = LoadFlatTileCache(dir);
	const auto handle = navMesh->AddObstacle(One(WALL));
	navMesh->RemoveObstacle(handle);
	navMesh->FlushTileCache();
	EXPECT_TRUE(IsWalkable(*navMesh, NiPoint3{ 0.0f, 0.0f, 0.0f }));
}

TEST_F(NavTileCacheTest, TheCrowdWalksRoundAnObstacle) {
	TestTempDir dir("tilecache");
	auto navMesh = LoadFlatTileCache(dir);
	ASSERT_TRUE(navMesh->InitCrowd(4));
	const auto handle = navMesh->AddObstacle(One(WALL));
	navMesh->FlushTileCache();

	const auto agent = navMesh->AddAgent(NiPoint3{ -10.0f, 0.0f, 0.0f }, dNavAgentParams{ 0.5f, 2.0f, 5.0f, 40.0f });
	ASSERT_GE(agent, 0);
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, NiPoint3{ 10.0f, 0.0f, 0.0f }));
	float maxZ = 0.0f;
	for (float time = 0.0f; time < 20.0f; time += 0.05f) {
		navMesh->UpdateCrowd(0.05f);
		const auto position = navMesh->GetAgentPosition(agent);
		maxZ = std::max(maxZ, std::abs(position.z));
		// Never on the wall
		EXPECT_FALSE(std::abs(position.x) < 1.0f && std::abs(position.z) < 8.0f) << position.x << " " << position.z;
	}
	EXPECT_GT(maxZ, 8.0f);
	EXPECT_NEAR(navMesh->GetAgentPosition(agent).x, 10.0f, 0.5f);

	// With the wall gone (rebuilt in the crowd's update) it walks straight back
	navMesh->RemoveObstacle(handle);
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, NiPoint3{ -10.0f, 0.0f, 0.0f }));
	maxZ = 0.0f;
	for (float time = 0.0f; time < 10.0f; time += 0.05f) {
		navMesh->UpdateCrowd(0.05f);
		maxZ = std::max(maxZ, std::abs(navMesh->GetAgentPosition(agent).z));
	}
	EXPECT_LT(maxZ, 1.0f);
	EXPECT_NEAR(navMesh->GetAgentPosition(agent).x, -10.0f, 0.5f);
}

TEST_F(NavTileCacheTest, ClosedPolygonsStayClosedWhenTheirTileIsRebuilt) {
	TestTempDir dir("tilecache");
	auto navMesh = LoadFlatTileCache(dir);
	// A door closes the ground at (-5, 0, -5)
	const NiPoint3 door{ -5.0f, 0.0f, -5.0f };
	const auto doorPoly = navMesh->FindPoly(door);
	ASSERT_NE(doorPoly, 0u);
	const std::vector<dNavPolyRef> doorPolys = { doorPoly };
	navMesh->AddPolyBlocker(doorPolys);
	EXPECT_FALSE(navMesh->IsPolyOpen(navMesh->FindPoly(door)));

	// A smashable in the same tile: the tile is rebuilt with new polygons, and the door's is closed again
	const auto crate = navMesh->AddObstacle(One(Cylinder(NiPoint3{ -7.0f, 0.0f, -7.0f }, 0.5f, 1.0f)));
	navMesh->FlushTileCache();
	EXPECT_FALSE(navMesh->IsPolyOpen(navMesh->FindPoly(door)));
	EXPECT_FALSE(navMesh->IsPolyOpen(doorPoly));
	navMesh->RemoveObstacle(crate);
	navMesh->FlushTileCache();
	EXPECT_FALSE(navMesh->IsPolyOpen(navMesh->FindPoly(door)));

	// Opened with the ref it was closed with
	navMesh->RemovePolyBlocker(doorPolys);
	EXPECT_TRUE(navMesh->IsPolyOpen(navMesh->FindPoly(door)));
}

namespace {
	// A layer whose first row is one region and whose second row is `teeth` single cells, each its own region touching
	// the first: the first row's region has `teeth` neighbours
	dtStatus BuildCombRegions(const int32_t teeth) {
		const int32_t width = teeth * 2;
		constexpr int32_t HEIGHT = 2;
		dtTileCacheLayerHeader header{};
		header.width = static_cast<unsigned char>(width);
		header.height = HEIGHT;
		std::vector<unsigned char> heights(width * HEIGHT, 0);
		std::vector<unsigned char> areas(width * HEIGHT, DT_TILECACHE_NULL_AREA);
		std::vector<unsigned char> cons(width * HEIGHT, 0);
		std::vector<unsigned char> regs(width * HEIGHT, 0xff);
		for (int32_t x = 0; x < width; x++) areas[x] = DT_TILECACHE_WALKABLE_AREA;
		for (int32_t x = 0; x < width; x += 2) areas[x + width] = DT_TILECACHE_WALKABLE_AREA;
		dtTileCacheLayer layer{};
		layer.header = &header;
		layer.heights = heights.data();
		layer.areas = areas.data();
		layer.cons = cons.data();
		layer.regs = regs.data();
		dtTileCacheAlloc alloc;
		return dtBuildTileCacheRegions(&alloc, layer, 1);
	}
}

TEST(NavTileCacheRegionsTest, ARegionWithMoreThanSixteenNeighboursFailsTheBuild) {
	// 16 neighbours fit a region's list
	EXPECT_TRUE(dtStatusSucceed(BuildCombRegions(16)));
	// A 17th overran it (recastnavigation issue 452): the build now fails instead
	const auto status = BuildCombRegions(17);
	EXPECT_TRUE(dtStatusFailed(status));
	EXPECT_TRUE(dtStatusDetail(status, DT_BUFFER_TOO_SMALL));
	const auto many = BuildCombRegions(100);
	EXPECT_TRUE(dtStatusFailed(many));
	EXPECT_TRUE(dtStatusDetail(many, DT_BUFFER_TOO_SMALL));
}

TEST_F(NavTileCacheTest, ATileThatFailsToRebuildKeepsItsOldPolygons) {
	TestTempDir dir("tilecache");
	// Obstacles grown by next to nothing, so a thin one cuts a single cell
	auto set = NavTileCacheTestUtils::BuildFlatSet();
	set.header.cacheParams.walkableRadius = 0.01f;
	NavTileCacheTestUtils::WriteSet(set, dir.Path() / (std::to_string(ZONE) + ".tcbin"));
	auto navMesh = std::make_unique<dNavMesh>(ZONE, dir.Path(), dNavMesh::eTileCacheMode::WHEN_PRESENT);
	ASSERT_TRUE(navMesh->HasTileCache());

	// Two combs across the middle tile (x and z -4.8 to 4.8): rows of 16 one cell posts 0.6 apart at z -2 and 2. A tile
	// cache layer is 32 cells wide, so a comb has 16 teeth; the ground between the combs is one region touching all 32
	const NiPoint3 post{ 0.15f, 0.0f, -2.0f };
	const NiPoint3 between{ 0.15f, 0.0f, 0.0f };
	ASSERT_TRUE(IsWalkable(*navMesh, post));
	const auto before = navMesh->FindPoly(post);
	const auto beforeBetween = navMesh->FindPoly(between);
	ASSERT_NE(before, 0u);
	std::vector<dNavFootprint> posts;
	for (const float z : { -2.0f, 2.0f }) {
		for (int32_t i = -8; i < 8; i++) posts.push_back(Box(NiPoint3{ 0.6f * i, 1.0f, z }, NiPoint3{ 0.02f, 1.0f, 0.7f }, 0.0f));
	}
	const auto combs = navMesh->AddObstacle(posts);
	ASSERT_NE(combs, 0u);
	// And a crate in another tile
	const NiPoint3 crateAt{ -20.0f, 0.0f, -20.0f };
	const auto crate = navMesh->AddObstacle(One(Cylinder(crateAt, 1.0f, 1.0f)));
	navMesh->FlushTileCache();

	// The middle tile's rebuild failed and was logged; it still has its old polygons, uncut
	EXPECT_EQ(navMesh->GetFailedTileRebuilds(), 1);
	EXPECT_TRUE(IsWalkable(*navMesh, post));
	EXPECT_EQ(navMesh->FindPoly(post), before);
	EXPECT_EQ(navMesh->FindPoly(between), beforeBetween);
	// The other tile was rebuilt
	EXPECT_FALSE(IsWalkable(*navMesh, crateAt));

	// Without one comb the tile rebuilds fine, with the other comb cut
	navMesh->RemoveObstacle(combs);
	posts.resize(16);
	const auto comb = navMesh->AddObstacle(posts);
	navMesh->FlushTileCache();
	EXPECT_EQ(navMesh->GetFailedTileRebuilds(), 1);
	EXPECT_FALSE(IsWalkable(*navMesh, post));
	EXPECT_NE(navMesh->FindPoly(between), beforeBetween);

	navMesh->RemoveObstacle(comb);
	navMesh->RemoveObstacle(crate);
	navMesh->FlushTileCache();
	EXPECT_EQ(navMesh->GetFailedTileRebuilds(), 1);
	EXPECT_TRUE(IsWalkable(*navMesh, post));
	EXPECT_TRUE(IsWalkable(*navMesh, crateAt));
}

// Footprints: placing an asset's shapes with an object

TEST_F(NavFootprintsTest, AssetNamesAreNormalized) {
	EXPECT_EQ(dNavFootprints::NormalizeAssetName("Env\\Foo.HKX"), "env/foo.hkx");
	EXPECT_EQ(dNavFootprints::NormalizeAssetName("str//a.hkx"), "str/a.hkx");
	EXPECT_EQ(dNavFootprints::NormalizeAssetName("\\\\Miscellaneous\\\\Hemisphere.hkx"), "miscellaneous/hemisphere.hkx");
	EXPECT_EQ(dNavFootprints::NormalizeAssetName("/a/\\b/"), "a/b/");
	EXPECT_EQ(dNavFootprints::NormalizeAssetName(""), "");

	dNavFootprints footprints;
	footprints.AddAsset("Env\\Crate.hkx", { dNavObstacleShape::Box(NiPoint3{ 0.0f, 1.0f, 0.0f }, NiPoint3{ 1.0f, 1.0f, 1.0f }, 0.0f) });
	EXPECT_NE(footprints.GetAssetShapes("env/crate.hkx"), nullptr);
	EXPECT_NE(footprints.GetAssetShapes("/ENV//crate.HKX"), nullptr);
	EXPECT_EQ(footprints.GetAssetShapes("env/other.hkx"), nullptr);
}

TEST_F(NavFootprintsTest, ShapesArePlacedWithTheObject) {
	const std::vector<dNavObstacleShape> shapes = {
		dNavObstacleShape::Box(NiPoint3{ 1.0f, 0.5f, 2.0f }, NiPoint3{ 1.0f, 0.5f, 0.25f }, 0.3f),
		dNavObstacleShape::Cylinder(NiPoint3{ 0.5f, 0.0f, 0.0f }, 1.0f, 2.0f),
	};
	// Turned a quarter about +Y: x goes to -z, z to x
	const auto rotation = glm::angleAxis(NAV_PI / 2.0f, glm::vec3(0.0f, 1.0f, 0.0f));
	const auto placed = PhysicsFootprints::Place(shapes, NiPoint3{ 10.0f, 5.0f, -3.0f }, rotation, 2.0f);
	ASSERT_EQ(placed.size(), 2u);

	EXPECT_EQ(placed[0].shape, dNavFootprint::eShape::BOX);
	EXPECT_NEAR(placed[0].center.x, 14.0f, 1e-4f);
	EXPECT_NEAR(placed[0].center.y, 6.0f, 1e-4f);
	EXPECT_NEAR(placed[0].center.z, -5.0f, 1e-4f);
	EXPECT_NEAR(placed[0].halfExtents.x, 2.0f, 1e-5f);
	EXPECT_NEAR(placed[0].halfExtents.y, 1.0f, 1e-5f);
	EXPECT_NEAR(placed[0].halfExtents.z, 0.5f, 1e-5f);
	EXPECT_NEAR(placed[0].yaw, 0.3f + NAV_PI / 2.0f, 1e-4f);

	EXPECT_EQ(placed[1].shape, dNavFootprint::eShape::CYLINDER);
	EXPECT_NEAR(placed[1].center.x, 10.0f, 1e-4f);
	EXPECT_NEAR(placed[1].center.y, 5.0f, 1e-4f);
	EXPECT_NEAR(placed[1].center.z, -4.0f, 1e-4f);
	EXPECT_NEAR(placed[1].radius, 2.0f, 1e-5f);
	EXPECT_NEAR(placed[1].height, 4.0f, 1e-5f);

	// Not turned, not scaled: as in the asset
	const auto same = PhysicsFootprints::Place(shapes, NiPoint3{ 0.0f, 0.0f, 0.0f }, QuatUtils::IDENTITY, 1.0f);
	EXPECT_NEAR(same[0].center.x, 1.0f, 1e-5f);
	EXPECT_NEAR(same[0].center.z, 2.0f, 1e-5f);
	EXPECT_NEAR(same[0].yaw, 0.3f, 1e-5f);
}

TEST_F(NavFootprintsTest, ABoxTurnsWithTheObjectAboutTheVerticalAxis) {
	const std::vector<dNavObstacleShape> box = { dNavObstacleShape::Box(NiPoint3{ 0.0f, 0.0f, 0.0f }, NiPoint3{ 1.0f, 1.0f, 1.0f }, 0.0f) };
	for (const float yaw : { 0.0f, 0.5f, -1.2f, 2.5f }) {
		const auto placed = PhysicsFootprints::Place(box, NiPoint3Constant::ZERO, glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)), 1.0f);
		EXPECT_NEAR(placed[0].yaw, yaw, 1e-4f) << yaw;
	}
	// The box's own x axis turned by the yaw is (cos yaw, 0, -sin yaw), as the tile cache marks boxes
	const float yaw = 0.7f;
	const glm::vec3 x = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::vec3(1.0f, 0.0f, 0.0f);
	EXPECT_NEAR(x.x, std::cos(yaw), 1e-5f);
	EXPECT_NEAR(x.z, -std::sin(yaw), 1e-5f);
	// A tilted object keeps only its turn about the vertical
	const auto tilted = glm::angleAxis(0.5f, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(0.3f, glm::vec3(1.0f, 0.0f, 0.0f));
	EXPECT_NEAR(PhysicsFootprints::Place(box, NiPoint3Constant::ZERO, tilted, 1.0f)[0].yaw, 0.5f, 1e-4f);
}

TEST_F(NavFootprintsTest, LoadsTheFootprintsFile) {
	TestTempDir dir("footprints");
	const auto path = dir.Path() / "footprints.sqlite";
	sqlite3* db = nullptr;
	ASSERT_EQ(sqlite3_open(path.string().c_str(), &db), SQLITE_OK);
	const char* sql =
		"CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT);"
		"CREATE TABLE assets(asset TEXT PRIMARY KEY, triangles INTEGER, ymin REAL, ymax REAL, outline_area REAL, shapes_area REAL);"
		"CREATE TABLE shapes(asset TEXT, idx INTEGER, kind TEXT, cx REAL, cy REAL, cz REAL, hx REAL, hy REAL, hz REAL, yaw REAL, radius REAL, height REAL, PRIMARY KEY (asset, idx));"
		"CREATE TABLE lots(lot INTEGER PRIMARY KEY, asset TEXT, component_type INTEGER, collision_group INTEGER, pc_shape_type INTEGER, static INTEGER);"
		"INSERT INTO shapes VALUES('env/crate.hkx', 1, 'box', 2, 0.5, 0, 0.5, 0.5, 0.5, 0.25, NULL, NULL);"
		"INSERT INTO shapes VALUES('env/crate.hkx', 0, 'box', 0, 1, 0, 1, 1, 1, 0, NULL, NULL);"
		"INSERT INTO shapes VALUES('miscellaneous/hemisphere.hkx', 0, 'cylinder', -0.1, 0, -0.1, NULL, NULL, NULL, NULL, 4.65, 4.65);"
		"INSERT INTO lots VALUES(1234, 'env/crate.hkx', 3, 1, 0, 1);"
		"INSERT INTO lots VALUES(15, 'miscellaneous/hemisphere.hkx', 40, 3, 0, 1);";
	ASSERT_EQ(sqlite3_exec(db, sql, nullptr, nullptr, nullptr), SQLITE_OK);
	sqlite3_close(db);

	dNavFootprints footprints;
	ASSERT_TRUE(footprints.Load(path));
	EXPECT_EQ(footprints.GetAssetCount(), 2u);
	EXPECT_EQ(footprints.GetLotCount(), 2u);
	const auto* const crate = footprints.GetAssetShapes("Env\\Crate.hkx");
	ASSERT_NE(crate, nullptr);
	ASSERT_EQ(crate->size(), 2u);
	// In idx order
	EXPECT_FLOAT_EQ((*crate)[0].center.y, 1.0f);
	EXPECT_FLOAT_EQ((*crate)[1].center.x, 2.0f);
	EXPECT_FLOAT_EQ((*crate)[1].yaw, 0.25f);
	const auto* const hemisphere = footprints.GetAssetShapes("miscellaneous/hemisphere.hkx");
	ASSERT_NE(hemisphere, nullptr);
	EXPECT_EQ((*hemisphere)[0].kind, dNavObstacleShape::eKind::CYLINDER);
	EXPECT_FLOAT_EQ((*hemisphere)[0].radius, 4.65f);
	ASSERT_NE(footprints.GetLot(1234), nullptr);
	EXPECT_EQ(footprints.GetLot(1234)->asset, "env/crate.hkx");
	EXPECT_EQ(footprints.GetLot(1234)->componentType, 3);
	EXPECT_EQ(footprints.GetLot(99), nullptr);

	EXPECT_FALSE(footprints.Load(dir.Path() / "missing.sqlite"));
}

// The objects that cut the navmesh while they stand

class NavObstacleComponentTest : public GameDependenciesTest {
protected:
	static constexpr LOT CRATE = 14101;
	static constexpr LOT HEMISPHERE = 14102;

	void SetUp() override {
		SetUpDependencies();
		auto navMesh = LoadFlatTileCache(dir);
		auto footprints = std::make_unique<dNavFootprints>();
		// A 4 x 2 x 4 crate standing on its position
		footprints->AddAsset("env/crate.hkx", { dNavObstacleShape::Box(NiPoint3{ 0.0f, 1.0f, 0.0f }, NiPoint3{ 2.0f, 1.0f, 2.0f }, 0.0f) });
		footprints->AddAsset("env/other.hkx", { dNavObstacleShape::Cylinder(NiPoint3{ 0.0f, 0.0f, 0.0f }, 1.5f, 2.0f) });
		footprints->AddLot(CRATE, "env/crate.hkx", 3);
		// Its physics is a phantom
		footprints->AddLot(HEMISPHERE, "env/other.hkx", 40);
		dpWorld::SetFootprints(std::move(footprints));
		dpWorld::SetNavMesh(navMesh.release());
	}

	void TearDown() override {
		entities.clear();
		dpWorld::SetNavMesh(nullptr);
		dpWorld::SetFootprints(nullptr);
		TearDownDependencies();
	}

	Entity* MakeObject(const LWOOBJID id, const LOT lot, const NiPoint3& position) {
		info.lot = lot;
		info.pos = position;
		info.rot = QuatUtils::IDENTITY;
		info.scale = 1.0f;
		return entities.emplace_back(std::make_unique<Entity>(id, info)).get();
	}

	static bool IsCut(const NiPoint3& point) {
		auto* const navMesh = dpWorld::GetNavMesh();
		navMesh->FlushTileCache();
		return !IsWalkable(*navMesh, point);
	}

	TestTempDir dir{ "navobstacles" };
	std::vector<std::unique_ptr<Entity>> entities;
};

TEST_F(NavObstacleComponentTest, SmashableDoesNotCutNavmeshDecidesWhetherASmashableCuts) {
	auto* const crate = MakeObject(1, CRATE, NiPoint3Constant::ZERO);
	crate->AddComponent<SimplePhysicsComponent>(-1);
	crate->AddComponent<DestroyableComponent>(-1);
	EXPECT_TRUE(DestroyableComponent::CutsNavmesh(*crate));
	crate->SetVar<bool>(u"SmashableDoesNotCutNavmesh", true);
	EXPECT_FALSE(DestroyableComponent::CutsNavmesh(*crate));
	crate->SetVar<bool>(u"SmashableDoesNotCutNavmesh", false);
	EXPECT_TRUE(DestroyableComponent::CutsNavmesh(*crate));
	crate->SetVar<int32_t>(u"SmashableDoesNotCutNavmesh", 1);
	EXPECT_FALSE(DestroyableComponent::CutsNavmesh(*crate));

	// Without simple physics, or when it walks: no
	auto* const walker = MakeObject(2, CRATE, NiPoint3Constant::ZERO);
	walker->AddComponent<DestroyableComponent>(-1);
	EXPECT_FALSE(DestroyableComponent::CutsNavmesh(*walker));
	walker->AddComponent<ControllablePhysicsComponent>(-1);
	EXPECT_FALSE(DestroyableComponent::CutsNavmesh(*walker));
}

TEST_F(NavObstacleComponentTest, ASmashableCutsWhileItStandsAndNotOnceSmashed) {
	const NiPoint3 at{ 5.0f, 0.0f, 5.0f };
	auto* const crate = MakeObject(1, CRATE, at);
	crate->AddComponent<SimplePhysicsComponent>(-1);
	auto* const destroyable = crate->AddComponent<DestroyableComponent>(-1);
	destroyable->Startup();
	ASSERT_NE(destroyable->GetNavmeshObstacle(), 0u);
	EXPECT_TRUE(IsCut(at));
	// Its 2 half width, grown by the agent radius
	EXPECT_TRUE(IsCut(at + NiPoint3{ 2.4f, 0.0f, 0.0f }));
	EXPECT_FALSE(IsCut(at + NiPoint3{ 3.5f, 0.0f, 0.0f }));

	destroyable->Die(nullptr, eKillType::VIOLENT);
	EXPECT_EQ(destroyable->GetNavmeshObstacle(), 0u);
	EXPECT_FALSE(IsCut(at));

	// Respawned (a new object): it cuts again
	auto* const respawned = MakeObject(2, CRATE, at);
	respawned->AddComponent<SimplePhysicsComponent>(-1);
	auto* const again = respawned->AddComponent<DestroyableComponent>(-1);
	again->Startup();
	EXPECT_TRUE(IsCut(at));
	// Gone with the object
	entities.pop_back();
	EXPECT_FALSE(IsCut(at));
	EXPECT_EQ(dpWorld::GetNavMesh()->GetObstacleCount(), 0u);
}

TEST_F(NavObstacleComponentTest, ASmashableTheLevelSaysDoesNotCutLeavesTheNavmesh) {
	const NiPoint3 at{ -5.0f, 0.0f, 5.0f };
	auto* const crate = MakeObject(1, CRATE, at);
	crate->SetVar<bool>(u"SmashableDoesNotCutNavmesh", true);
	auto* const physics = crate->AddComponent<SimplePhysicsComponent>(-1);
	auto* const destroyable = crate->AddComponent<DestroyableComponent>(-1);
	destroyable->Startup();
	physics->Startup();
	EXPECT_EQ(destroyable->GetNavmeshObstacle(), 0u);
	EXPECT_EQ(physics->GetNavmeshObstacle(), 0u);
	EXPECT_FALSE(IsCut(at));
}

TEST_F(NavObstacleComponentTest, TheLevelsHkxNameAndRotationAreUsed) {
	const NiPoint3 at{ -5.0f, 0.0f, -5.0f };
	auto* const crate = MakeObject(1, HEMISPHERE, at);
	// The level's own collision file: the crate, turned a quarter (still a square)
	crate->SetVar<std::u16string>(u"hkx_name", u"Env\\Crate.HKX");
	crate->AddComponent<SimplePhysicsComponent>(-1);
	auto* const destroyable = crate->AddComponent<DestroyableComponent>(-1);
	destroyable->Startup();
	EXPECT_NE(destroyable->GetNavmeshObstacle(), 0u);
	EXPECT_TRUE(IsCut(at));

	// A phantom LOT without one: nothing
	auto* const phantom = MakeObject(2, HEMISPHERE, NiPoint3{ 5.0f, 0.0f, -5.0f });
	phantom->AddComponent<SimplePhysicsComponent>(-1);
	auto* const phantomDestroyable = phantom->AddComponent<DestroyableComponent>(-1);
	phantomDestroyable->Startup();
	EXPECT_EQ(phantomDestroyable->GetNavmeshObstacle(), 0u);
	// markedAsPhantom: nothing
	auto* const marked = MakeObject(3, CRATE, NiPoint3{ 5.0f, 0.0f, 5.0f });
	marked->SetVar<bool>(u"markedAsPhantom", true);
	marked->AddComponent<SimplePhysicsComponent>(-1);
	auto* const markedDestroyable = marked->AddComponent<DestroyableComponent>(-1);
	markedDestroyable->Startup();
	EXPECT_EQ(markedDestroyable->GetNavmeshObstacle(), 0u);
}

TEST_F(NavObstacleComponentTest, ABlockerSpawnedAtRunTimeCuts) {
	const NiPoint3 at{ 0.0f, 0.0f, -10.0f };
	auto* const blocker = MakeObject(1, CRATE, at);
	auto* const physics = blocker->AddComponent<SimplePhysicsComponent>(-1);
	EXPECT_TRUE(SimplePhysicsComponent::IsSpawnedBlocker(*blocker, SimplePhysicsComponent::MOTION_TYPE_FIXED));
	EXPECT_FALSE(SimplePhysicsComponent::IsSpawnedBlocker(*blocker, SimplePhysicsComponent::MOTION_TYPE_KEYFRAMED));
	physics->Startup();
	EXPECT_NE(physics->GetNavmeshObstacle(), 0u);
	EXPECT_TRUE(IsCut(at));
	entities.clear();
	EXPECT_FALSE(IsCut(at));

	// Placed in a scene: the navmesh was built with it
	info.scene = 3;
	auto* const placed = MakeObject(2, CRATE, at);
	info.scene = -1;
	EXPECT_FALSE(SimplePhysicsComponent::IsSpawnedBlocker(*placed, SimplePhysicsComponent::MOTION_TYPE_FIXED));
}

TEST_F(NavObstacleComponentTest, WithoutATileCacheNothingCuts) {
	dpWorld::SetNavMesh(NavMeshTestUtils::MakeFlatNavMesh(20.0f, false).release());
	auto* const crate = MakeObject(1, CRATE, NiPoint3Constant::ZERO);
	crate->AddComponent<SimplePhysicsComponent>(-1);
	auto* const destroyable = crate->AddComponent<DestroyableComponent>(-1);
	destroyable->Startup();
	EXPECT_EQ(destroyable->GetNavmeshObstacle(), 0u);
}

// The real zones' sets (the navmesh tool's output): load time and memory. Set DLU_TCBIN_DIR to the folder with
// 1100.tcbin, 1200.tcbin and 1400.tcbin to run it.
namespace {
	std::atomic<int64_t> g_DetourBytes{ 0 };
	std::atomic<int64_t> g_DetourPeak{ 0 };

	void* CountingAlloc(size_t size, dtAllocHint) {
		auto* const block = static_cast<int64_t*>(std::malloc(size + 16));
		if (!block) return nullptr;
		block[0] = static_cast<int64_t>(size);
		const auto now = g_DetourBytes += static_cast<int64_t>(size);
		int64_t peak = g_DetourPeak;
		while (now > peak && !g_DetourPeak.compare_exchange_weak(peak, now)) {}
		return reinterpret_cast<unsigned char*>(block) + 16;
	}

	void CountingFree(void* ptr) {
		if (!ptr) return;
		auto* const block = reinterpret_cast<int64_t*>(static_cast<unsigned char*>(ptr) - 16);
		g_DetourBytes -= block[0];
		std::free(block);
	}
}

TEST_F(NavTileCacheRealZonesTest, LoadTimeAndMemory) {
	const char* const dir = std::getenv("DLU_TCBIN_DIR");
	if (!dir) GTEST_SKIP() << "DLU_TCBIN_DIR not set";
	for (const uint32_t zone : { 1100u, 1200u, 1400u }) {
		if (!std::filesystem::exists(std::filesystem::path(dir) / (std::to_string(zone) + ".tcbin"))) continue;
		dtAllocSetCustom(CountingAlloc, CountingFree);
		g_DetourBytes = 0;
		g_DetourPeak = 0;
		{
			dNavMesh navMesh(zone, dir, dNavMesh::eTileCacheMode::WHEN_PRESENT);
			ASSERT_TRUE(navMesh.HasTileCache()) << zone;
			const auto& stats = navMesh.GetLoadStats();
			std::printf("zone %u: %d layers, %.1f MiB compressed, loaded in %.2f s, Detour memory %.1f MiB (peak %.1f MiB)\n",
				zone, stats.layers, stats.compressedBytes / 1048576.0, stats.seconds, g_DetourBytes / 1048576.0, g_DetourPeak / 1048576.0);

			// An obstacle's rebuild
			const auto start = std::chrono::steady_clock::now();
			const auto handle = navMesh.AddObstacle(One(Box(navMesh.NearestPoint(NiPoint3{ 0.0f, 0.0f, 0.0f }, 1000.0f) + NiPoint3{ 0.0f, 1.0f, 0.0f }, NiPoint3{ 2.0f, 1.0f, 2.0f }, 0.0f)));
			navMesh.FlushTileCache();
			navMesh.RemoveObstacle(handle);
			navMesh.FlushTileCache();
			std::printf("zone %u: add + remove of a 4 x 4 box: %.2f ms\n", zone, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
		}
		dtAllocSetCustom(nullptr, nullptr);
	}
}

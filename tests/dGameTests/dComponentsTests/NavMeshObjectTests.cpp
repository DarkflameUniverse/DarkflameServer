// Doors, gates and quick builds on the navmesh: a built quick build wall and a closed gate close the ground they stand
// on, a quick build bridge's deck is only walked on once it is built, and a gate lifted out of the way opens again.
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "CDPhysicsComponentTable.h"
#include "dpWorld.h"
#include "Entity.h"
#include "eQuickBuildState.h"
#include "GameMessages.h"
#include "QuickBuildMessages.h"
#include "eReplicaComponentType.h"
#include "MovingPlatformComponent.h"
#include "NavMeshTestUtils.h"
#include "PhysicsFootprints.h"
#include "dNavFootprints.h"
#include "QuickBuildComponent.h"
#include "SimplePhysicsComponent.h"

#include <glm/gtc/constants.hpp>

#include <memory>
#include <string>

namespace {
	// The strip (NavMeshTestUtils::MakeStripMesh): five polygons 10 long along x at y = 0; the objects stand across the
	// middle one, x 20 to 30
	const NiPoint3 START{ 5.0f, 0.0f, 0.0f };
	const NiPoint3 END{ 45.0f, 0.0f, 0.0f };
	const NiPoint3 MIDDLE{ 25.0f, 0.0f, 0.0f };
	constexpr float DOOR_START_X = 20.0f;

	// GF - Rebuildable Jail Wall: a quick build wall 12.8 long, 7.7 tall and 1 thick
	constexpr LOT JAIL_WALL_LOT = 7100;
	constexpr int32_t JAIL_WALL_PHYSICS = 9100;
	const std::string WALL_ASSET = "re\\re_nim_ag_sentinal_wall_rebuild.hkx";
	// AG - Gap Platform: a quick build bridge 14.4 wide, 25.7 long and 1.2 deep
	constexpr LOT GAP_PLATFORM_LOT = 6447;
	constexpr int32_t GAP_PLATFORM_PHYSICS = 9101;
	const std::string GAP_PLATFORM_ASSET = "env\\env_nim_ag_monument_platform_quickbuild.hkx";
	// A gate on a simple mover that lifts it 10 up in a second, with the wall's shape
	constexpr LOT GATE_LOT = 90001;
	constexpr int32_t GATE_PHYSICS = 9102;
	constexpr int32_t GATE_PLATFORM = 4201;
	// An object whose asset has no shape the server knows
	constexpr LOT UNKNOWN_LOT = 90002;
	constexpr int32_t UNKNOWN_PHYSICS = 9103;

	// A quarter turn: the wall's length runs across the strip
	NiQuaternion Across() { return QuatUtils::AxisAngle(NiPoint3Constant::UNIT_Y, glm::half_pi<float>()); }

	void AddSimplePhysics(const LOT lot, const int32_t id, const std::string& asset) {
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::SIMPLE_PHYSICS) << 32 | static_cast<uint64_t>(lot), id);
		registry.insert_or_assign(static_cast<uint64_t>(lot), 0);
		CDPhysicsComponent row{};
		row.id = id;
		row.physicsAsset = asset;
		row.collisionGroup = 1;
		CDClientManager::GetEntriesMutable<CDPhysicsComponentTable>().insert_or_assign(static_cast<uint32_t>(id), row);
	}
}

class NavMeshObjectTest : public GameDependenciesTest {
protected:
	dNavMesh* navMesh{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE MovingPlatforms (id INTEGER, platformIsSimpleMover INTEGER, platformMoveX REAL, platformMoveY REAL, platformMoveZ REAL, platformMoveTime REAL, platformStartAtEnd INTEGER, description TEXT);");
		CDClientDatabase::ExecuteDML("INSERT INTO MovingPlatforms VALUES (4201, 1, 0.0, 10.0, 0.0, 1.0, 0, 'A gate that lifts');");
		AddSimplePhysics(JAIL_WALL_LOT, JAIL_WALL_PHYSICS, WALL_ASSET);
		AddSimplePhysics(GAP_PLATFORM_LOT, GAP_PLATFORM_PHYSICS, GAP_PLATFORM_ASSET);
		AddSimplePhysics(GATE_LOT, GATE_PHYSICS, WALL_ASSET);
		AddSimplePhysics(UNKNOWN_LOT, UNKNOWN_PHYSICS, "env\\not_a_known_asset.hkx");
		// The shapes the footprints file has for the wall and the platform
		auto footprints = std::make_unique<dNavFootprints>();
		footprints->AddAsset(WALL_ASSET, { dNavObstacleShape::Box(NiPoint3{ 0.0f, 3.84f, 0.0f }, NiPoint3{ 6.4f, 3.84f, 0.4859f }, 0.0f) });
		footprints->AddAsset(GAP_PLATFORM_ASSET, { dNavObstacleShape::Box(NiPoint3{ -0.0014f, 0.7512f, -0.0281f }, NiPoint3{ 7.2227f, 0.5974f, 12.8535f }, 0.0f) });
		dpWorld::SetFootprints(std::move(footprints));
		navMesh = new dNavMesh(NavMeshTestUtils::MakeStripMesh());
		navMesh->InitCrowd();
		dpWorld::SetNavMesh(navMesh);
	}

	void TearDown() override {
		dpWorld::Shutdown();
		TearDownDependencies();
	}

	std::unique_ptr<Entity> Object(const LOT lot, const LWOOBJID id, const NiPoint3& pos, const NiQuaternion& rot = QuatUtils::IDENTITY) {
		EntityInfo objectInfo = info;
		objectInfo.lot = lot;
		objectInfo.pos = pos;
		objectInfo.rot = rot;
		return std::make_unique<Entity>(id, objectInfo);
	}

	// A quick build there, built from the start (qbStrtBlt), loaded as the object's load does
	std::unique_ptr<Entity> QuickBuild(const LOT lot, const LWOOBJID id, const int32_t physics, const NiPoint3& pos, const NiQuaternion& rot = QuatUtils::IDENTITY) {
		auto entity = Object(lot, id, pos, rot);
		entity->SetVar<bool>(u"qbStrtBlt", true);
		entity->AddComponent<SimplePhysicsComponent>(physics);
		entity->AddComponent<QuickBuildComponent>(-1)->Startup();
		return entity;
	}

	bool MiddleOpen() const { return navMesh->IsPolyOpen(navMesh->FindPoly(MIDDLE)); }

	// Whether the server's path from one end of the strip to the other gets there
	bool PathGoesThrough() const {
		const auto path = navMesh->GetPath(START, END);
		return !path.empty() && path.back().x > END.x - 0.01f;
	}
};

TEST_F(NavMeshObjectTest, KnownShapesComeFromTheAssetName) {
	// Any spelling of the name
	EXPECT_EQ(PhysicsFootprints::AssetKey("RE\\\\re_NIM_ag_sentinal_wall_rebuild.HKX"), "re/re_nim_ag_sentinal_wall_rebuild.hkx");
	const auto shapes = PhysicsFootprints::Get("re\\re_nim_ag_sentinal_wall_rebuild.hkx");
	ASSERT_EQ(shapes.size(), 1u);
	EXPECT_EQ(shapes[0].kind, PhysicsFootprints::Shape::eKind::BOX);
	EXPECT_NEAR(shapes[0].halfExtents.x, 6.4f, 0.001f);
	EXPECT_NEAR(shapes[0].halfExtents.y, 3.84f, 0.001f);
	EXPECT_TRUE(PhysicsFootprints::Get("env\\not_a_known_asset.hkx").empty());

	// Placed turned a quarter and doubled: the box's middle 7.68 up, its length across z
	const auto placed = PhysicsFootprints::Place(shapes, MIDDLE, Across(), 2.0f);
	ASSERT_EQ(placed.size(), 1u);
	EXPECT_NEAR(placed[0].center.y, 7.68f, 0.001f);
	EXPECT_NEAR(placed[0].halfExtents.x, 12.8f, 0.001f);
	EXPECT_NEAR(std::abs(std::sin(placed[0].yaw)), 1.0f, 0.001f);
}

TEST_F(NavMeshObjectTest, ABuiltQuickBuildWallClosesTheWay) {
	auto wall = QuickBuild(JAIL_WALL_LOT, 500, JAIL_WALL_PHYSICS, MIDDLE, Across());
	auto* const quickBuild = wall->GetComponent<QuickBuildComponent>();
	auto* const physics = wall->GetComponent<SimplePhysicsComponent>();
	ASSERT_EQ(quickBuild->GetState(), eQuickBuildState::COMPLETED);
	EXPECT_EQ(physics->GetNavmeshBlockedPolys().size(), 1u);
	EXPECT_EQ(navMesh->GetPolyFlags(navMesh->FindPoly(MIDDLE)), dNavPolyFlags::WALK | dNavPolyFlags::BLOCKED);
	EXPECT_FALSE(PathGoesThrough());

	// Smashed and falling apart: open
	quickBuild->SetState(eQuickBuildState::RESETTING);
	EXPECT_TRUE(MiddleOpen());
	EXPECT_TRUE(PathGoesThrough());
	quickBuild->SetState(eQuickBuildState::OPEN);
	quickBuild->SetState(eQuickBuildState::BUILDING);
	EXPECT_TRUE(MiddleOpen());

	// Built again
	quickBuild->SetState(eQuickBuildState::COMPLETED);
	EXPECT_FALSE(MiddleOpen());
	EXPECT_FALSE(PathGoesThrough());
}

TEST_F(NavMeshObjectTest, AQuickBuildBridgeIsWalkedOnlyOnceBuilt) {
	// The deck's top is the floor: the shipped mesh has its deck
	auto bridge = QuickBuild(GAP_PLATFORM_LOT, 501, GAP_PLATFORM_PHYSICS, NiPoint3(25.0f, -1.35f, 0.0f));
	auto* const quickBuild = bridge->GetComponent<QuickBuildComponent>();
	auto* const physics = bridge->GetComponent<SimplePhysicsComponent>();
	EXPECT_TRUE(physics->GetNavmeshBlockedPolys().empty());
	ASSERT_EQ(physics->GetNavmeshSurfacePolys().size(), 1u);
	EXPECT_TRUE(physics->IsNavmeshSupporting());
	EXPECT_TRUE(MiddleOpen());
	EXPECT_TRUE(PathGoesThrough());

	quickBuild->SetState(eQuickBuildState::RESETTING);
	EXPECT_EQ(navMesh->GetPolyFlags(navMesh->FindPoly(MIDDLE)), dNavPolyFlags::WALK | dNavPolyFlags::UNSUPPORTED);
	EXPECT_FALSE(PathGoesThrough());
	quickBuild->SetState(eQuickBuildState::OPEN);
	EXPECT_FALSE(PathGoesThrough());

	// An enemy sent across waits on this side until it is built
	const auto agent = navMesh->AddAgent(START, dNavAgentParams{});
	ASSERT_GE(agent, 0);
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, END));
	for (int i = 0; i < 200; i++) navMesh->UpdateCrowd(0.05f);
	EXPECT_LE(navMesh->GetAgentPosition(agent).x, DOOR_START_X + 0.01f);

	quickBuild->SetState(eQuickBuildState::COMPLETED);
	EXPECT_TRUE(MiddleOpen());
	EXPECT_TRUE(PathGoesThrough());
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, END));
	for (int i = 0; i < 200; i++) navMesh->UpdateCrowd(0.05f);
	EXPECT_NEAR(navMesh->GetAgentPosition(agent).x, END.x, 0.5f);
}

TEST_F(NavMeshObjectTest, AnUnbuiltQuickBuildStartsOutOfTheWay) {
	auto wall = Object(JAIL_WALL_LOT, 502, MIDDLE, Across());
	auto* const physics = wall->AddComponent<SimplePhysicsComponent>(JAIL_WALL_PHYSICS);
	// A quick build loads open; SetState is how it changes, as the component's Startup reads it
	physics->SetNavmeshSolid(false);
	EXPECT_TRUE(physics->GetNavmeshBlockedPolys().empty());
	EXPECT_TRUE(MiddleOpen());
	physics->SetNavmeshSolid(true);
	EXPECT_FALSE(MiddleOpen());
}

TEST_F(NavMeshObjectTest, RemovingTheObjectGivesTheWayBack) {
	auto wall = QuickBuild(JAIL_WALL_LOT, 503, JAIL_WALL_PHYSICS, MIDDLE, Across());
	auto bridge = QuickBuild(GAP_PLATFORM_LOT, 504, GAP_PLATFORM_PHYSICS, NiPoint3(35.0f, -1.35f, 0.0f));
	bridge->GetComponent<QuickBuildComponent>()->SetState(eQuickBuildState::OPEN);
	EXPECT_FALSE(MiddleOpen());
	EXPECT_FALSE(navMesh->IsPolyOpen(navMesh->FindPoly(NiPoint3(35.0f, 0.0f, 0.0f))));
	wall.reset();
	bridge.reset();
	EXPECT_EQ(navMesh->GetPolyFlags(navMesh->FindPoly(MIDDLE)), dNavPolyFlags::WALK);
	EXPECT_EQ(navMesh->GetPolyFlags(navMesh->FindPoly(NiPoint3(35.0f, 0.0f, 0.0f))), dNavPolyFlags::WALK);
	EXPECT_TRUE(PathGoesThrough());
}

TEST_F(NavMeshObjectTest, TwoWallsOnOnePolygonBothHaveToOpen) {
	auto first = QuickBuild(JAIL_WALL_LOT, 505, JAIL_WALL_PHYSICS, MIDDLE, Across());
	auto second = QuickBuild(JAIL_WALL_LOT, 506, JAIL_WALL_PHYSICS, NiPoint3(25.5f, 0.0f, 0.0f), Across());
	first->GetComponent<QuickBuildComponent>()->SetState(eQuickBuildState::RESETTING);
	EXPECT_FALSE(MiddleOpen());
	second->GetComponent<QuickBuildComponent>()->SetState(eQuickBuildState::RESETTING);
	EXPECT_TRUE(MiddleOpen());
}

TEST_F(NavMeshObjectTest, AShapeTheServerDoesNotKnowChangesNothing) {
	auto object = QuickBuild(UNKNOWN_LOT, 507, UNKNOWN_PHYSICS, MIDDLE, Across());
	const auto* const physics = object->GetComponent<SimplePhysicsComponent>();
	EXPECT_TRUE(physics->GetNavmeshBlockedPolys().empty());
	EXPECT_TRUE(physics->GetNavmeshSurfacePolys().empty());
	EXPECT_TRUE(MiddleOpen());
}

TEST_F(NavMeshObjectTest, NoNavmeshNoChanges) {
	dpWorld::Shutdown();
	navMesh = nullptr;
	auto wall = QuickBuild(JAIL_WALL_LOT, 508, JAIL_WALL_PHYSICS, MIDDLE, Across());
	EXPECT_TRUE(wall->GetComponent<SimplePhysicsComponent>()->GetNavmeshBlockedPolys().empty());
	wall.reset();
}

// A gate on a moving platform: closed where it stands, open while it moves and once lifted out of the way, closed
// again when it comes back down
TEST_F(NavMeshObjectTest, AGateOpensWhenLiftedAndClosesWhenLowered) {
	auto gate = Object(GATE_LOT, 509, MIDDLE, Across());
	auto* const physics = gate->AddComponent<SimplePhysicsComponent>(GATE_PHYSICS);
	auto* const platform = gate->AddComponent<MovingPlatformComponent>(GATE_PLATFORM, "");
	ASSERT_NE(platform->GetSimpleMoverSubComponent(), nullptr);

	platform->Run(0.0f);
	EXPECT_FALSE(MiddleOpen());
	EXPECT_FALSE(PathGoesThrough());

	// Lifting
	platform->GotoWaypoint(1);
	platform->Run(0.11f);
	platform->Run(0.2f);
	EXPECT_GT(gate->GetPosition().y, 0.0f);
	EXPECT_TRUE(physics->GetNavmeshBlockedPolys().empty());
	EXPECT_TRUE(MiddleOpen());

	// Up and stopped, 10 over the floor: walked under
	platform->Run(1.1f);
	ASSERT_EQ(gate->GetPosition(), NiPoint3(25.0f, 10.0f, 0.0f));
	EXPECT_TRUE(MiddleOpen());
	EXPECT_TRUE(PathGoesThrough());

	// Lowered again
	platform->GotoWaypoint(0);
	platform->Run(0.11f);
	platform->Run(1.1f);
	ASSERT_EQ(gate->GetPosition(), MIDDLE);
	EXPECT_FALSE(MiddleOpen());
	EXPECT_FALSE(PathGoesThrough());
}

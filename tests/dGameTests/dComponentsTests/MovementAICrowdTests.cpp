#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "CDPhysicsComponentTable.h"
#include "ControllablePhysicsComponent.h"
#include "DestroyableComponent.h"
#include "dConfig.h"
#include "dpWorld.h"
#include "dZoneManager.h"
#include "Entity.h"
#include "EntityManager.h"
#include "MovementAIComponent.h"
#include "NavMeshTestUtils.h"
#include "Zone.h"

#include <functional>
#include <memory>
#include <vector>

// Objects with a movement AI walking through the zone's navmesh crowd
class MovementAICrowdTest : public GameDependenciesTest {
protected:
	// A walker with physics radius 1, height 2 and speed 5; one with no physics row
	static constexpr LOT WALKER = 14001;
	static constexpr LOT NO_PHYSICS = 14002;
	static constexpr int32_t WALKER_PHYSICS = 14500;

	void SetUp() override {
		SetUpDependencies();
		if (!CDClientDatabase::isConnected) {
			CDClientDatabase::Connect(":memory:");
			CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		}
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS WorldConfig (pegravityvalue REAL);");
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
		registry.insert_or_assign(static_cast<uint64_t>(WALKER), 0);
		registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::CONTROLLABLE_PHYSICS) << 32 | static_cast<uint64_t>(WALKER), WALKER_PHYSICS);
		registry.insert_or_assign(static_cast<uint64_t>(NO_PHYSICS), 0);
		CDPhysicsComponent physics{};
		physics.id = WALKER_PHYSICS;
		physics.speed = 5.0f;
		physics.playerRadius = 1.0f;
		physics.playerHeight = 2.0f;
		CDClientManager::GetEntriesMutable<CDPhysicsComponentTable>().insert_or_assign(WALKER_PHYSICS, physics);
	}

	void TearDown() override {
		// The objects leave the crowd before the navmesh goes
		entities.clear();
		dpWorld::SetNavMesh(nullptr);
		TearDownDependencies();
	}

	static void UseFlatNavMesh(const bool withCrowd = true) {
		dpWorld::SetNavMesh(NavMeshTestUtils::MakeFlatNavMesh(50.0f, withCrowd).release());
	}

	// A walker at the position, set to walk at its full speed (5)
	MovementAIComponent* MakeWalker(const LWOOBJID id, const NiPoint3& position, const LOT lot = WALKER) {
		info.lot = lot;
		info.pos = position;
		auto& entity = entities.emplace_back(std::make_unique<Entity>(id, info));
		entity->AddComponent<ControllablePhysicsComponent>(-1);
		auto* const movement = entity->AddComponent<MovementAIComponent>(-1, MovementAIInfo{});
		movement->SetMaxSpeed(1.0f);
		movement->SetCurrentSpeed(1.0f);
		return movement;
	}

	// The world loop: the crowd steps, then every object
	void Tick(const float seconds, const std::function<void()>& afterFrame = {}) {
		for (float time = 0.0f; time < seconds; time += FRAME) {
			dpWorld::UpdateCrowd(FRAME);
			for (auto& entity : entities) {
				if (auto* const movement = entity->GetComponent<MovementAIComponent>()) movement->Run(FRAME);
			}
			if (afterFrame) afterFrame();
		}
	}

	static float Distance2D(const NiPoint3& a, const NiPoint3& b) {
		return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
	}

	static constexpr float FRAME = 1.0f / 30.0f;
	std::vector<std::unique_ptr<Entity>> entities;
};

TEST_F(MovementAICrowdTest, ToggleIsOnUnlessSetToZero) {
	EXPECT_TRUE(dpWorld::IsCrowdEnabled());
	Game::config->SetDatabaseValues({ { "use_detour_crowd", "0" } }, {});
	EXPECT_FALSE(dpWorld::IsCrowdEnabled());
	Game::config->SetDatabaseValues({ { "use_detour_crowd", "1" } }, {});
	EXPECT_TRUE(dpWorld::IsCrowdEnabled());
	Game::config->SetDatabaseValues({}, {});
}

TEST_F(MovementAICrowdTest, CrowdShapeComesFromThePhysics) {
	EXPECT_EQ(MovementAIComponent::GetCrowdShape(WALKER), std::make_pair(1.0f, 2.0f));
	EXPECT_EQ(MovementAIComponent::GetCrowdShape(NO_PHYSICS), std::make_pair(0.5f, 2.0f));
}

TEST_F(MovementAICrowdTest, NoNavmeshWalksAloneAsBefore) {
	auto* const movement = MakeWalker(0x2001, NiPoint3(-10.0f, 0.0f, 0.0f));
	movement->Run(FRAME);
	EXPECT_EQ(movement->GetCrowdAgent(), -1);
	movement->SetDestination(NiPoint3(10.0f, 0.0f, 0.0f));
	Tick(6.0f);
	EXPECT_EQ(movement->GetCrowdAgent(), -1);
	EXPECT_TRUE(movement->AtFinalWaypoint());
	EXPECT_LT(Distance2D(movement->GetParent()->GetPosition(), NiPoint3(10.0f, 0.0f, 0.0f)), 0.5f);
}

TEST_F(MovementAICrowdTest, NavmeshWithoutCrowdWalksAloneAsBefore) {
	// What use_detour_crowd=0 leaves: the navmesh, no crowd
	UseFlatNavMesh(false);
	auto* const movement = MakeWalker(0x2002, NiPoint3(-10.0f, 0.0f, 0.0f));
	movement->Run(FRAME);
	EXPECT_EQ(movement->GetCrowdAgent(), -1);
	movement->SetDestination(NiPoint3(10.0f, 0.0f, 0.0f));
	Tick(6.0f);
	EXPECT_EQ(movement->GetCrowdAgent(), -1);
	EXPECT_TRUE(movement->AtFinalWaypoint());
	EXPECT_LT(Distance2D(movement->GetParent()->GetPosition(), NiPoint3(10.0f, 0.0f, 0.0f)), 0.5f);
}

TEST_F(MovementAICrowdTest, AgentIsAddedOnTheFirstUpdateAndRemovedWithTheObject) {
	UseFlatNavMesh();
	auto* const navMesh = dpWorld::GetNavMesh();
	auto* const movement = MakeWalker(0x2003, NiPoint3(3.0f, 0.0f, 4.0f));
	EXPECT_EQ(movement->GetCrowdAgent(), -1);
	movement->Run(FRAME);
	ASSERT_GE(movement->GetCrowdAgent(), 0);
	EXPECT_EQ(navMesh->GetCrowdAgentCount(), 1);
	EXPECT_LT(Distance2D(navMesh->GetAgentPosition(movement->GetCrowdAgent()), NiPoint3(3.0f, 0.0f, 4.0f)), 0.01f);

	entities.clear();
	EXPECT_EQ(navMesh->GetCrowdAgentCount(), 0);
}

TEST_F(MovementAICrowdTest, ObjectOffTheNavmeshGetsNoAgent) {
	UseFlatNavMesh();
	auto* const movement = MakeWalker(0x2004, NiPoint3(400.0f, 0.0f, 400.0f));
	movement->Run(FRAME);
	EXPECT_EQ(movement->GetCrowdAgent(), -1);
	EXPECT_EQ(dpWorld::GetNavMesh()->GetCrowdAgentCount(), 0);
}

TEST_F(MovementAICrowdTest, DeadObjectHasNoAgentUntilItIsBack) {
	UseFlatNavMesh();
	auto* const navMesh = dpWorld::GetNavMesh();
	auto* const movement = MakeWalker(0x2005, NiPoint3Constant::ZERO);
	auto* const destroyable = movement->GetParent()->AddComponent<DestroyableComponent>(-1);
	movement->Run(FRAME);
	ASSERT_GE(movement->GetCrowdAgent(), 0);

	destroyable->SetIsDead(true);
	movement->Run(FRAME);
	EXPECT_EQ(movement->GetCrowdAgent(), -1);
	EXPECT_EQ(navMesh->GetCrowdAgentCount(), 0);

	destroyable->SetIsDead(false);
	movement->Run(FRAME);
	EXPECT_GE(movement->GetCrowdAgent(), 0);
	EXPECT_EQ(navMesh->GetCrowdAgentCount(), 1);
}

TEST_F(MovementAICrowdTest, StandingAgentStaysOnItsObject) {
	UseFlatNavMesh();
	auto* const navMesh = dpWorld::GetNavMesh();
	auto* const movement = MakeWalker(0x2006, NiPoint3Constant::ZERO);
	movement->Run(FRAME);
	ASSERT_GE(movement->GetCrowdAgent(), 0);
	// Moved by something else (a warp, a script)
	movement->GetParent()->SetPosition(NiPoint3(8.0f, 0.0f, -6.0f));
	movement->Run(FRAME);
	EXPECT_LT(Distance2D(navMesh->GetAgentPosition(movement->GetCrowdAgent()), NiPoint3(8.0f, 0.0f, -6.0f)), 0.01f);
}

TEST_F(MovementAICrowdTest, CrowdWalksItToItsDestination) {
	UseFlatNavMesh();
	auto* const movement = MakeWalker(0x2007, NiPoint3(-10.0f, 0.0f, 0.0f));
	movement->SetDestination(NiPoint3(10.0f, 0.0f, 0.0f));
	ASSERT_GE(movement->GetCrowdAgent(), 0);
	EXPECT_FALSE(movement->AtFinalWaypoint());

	Tick(1.0f);
	const auto* const physics = movement->GetParent()->GetComponent<ControllablePhysicsComponent>();
	// The agent's velocity, at its speed (5)
	EXPECT_NEAR(physics->GetVelocity().x, 5.0f, 0.1f);
	EXPECT_LT(movement->GetParent()->GetPosition().x, -4.5f);
	EXPECT_EQ(movement->GetParent()->GetPosition(), dpWorld::GetNavMesh()->GetAgentPosition(movement->GetCrowdAgent()));

	Tick(5.0f);
	EXPECT_TRUE(movement->AtFinalWaypoint());
	EXPECT_LT(Distance2D(movement->GetParent()->GetPosition(), NiPoint3(10.0f, 0.0f, 0.0f)), 0.6f);
	EXPECT_EQ(physics->GetVelocity(), NiPoint3Constant::ZERO);
	// It stands: its agent too
	const auto stoodAt = movement->GetParent()->GetPosition();
	Tick(1.0f);
	EXPECT_EQ(movement->GetParent()->GetPosition(), stoodAt);
}

TEST_F(MovementAICrowdTest, SpeedMultiplierSlowsTheWalk) {
	UseFlatNavMesh();
	auto* const movement = MakeWalker(0x2008, NiPoint3(-20.0f, 0.0f, 0.0f));
	auto* const physics = movement->GetParent()->GetComponent<ControllablePhysicsComponent>();
	movement->SetDestination(NiPoint3(20.0f, 0.0f, 0.0f));
	Tick(1.0f);
	physics->SetSpeedMultiplier(0.5f);
	Tick(1.0f);
	EXPECT_NEAR(physics->GetVelocity().Length(), 2.5f, 0.1f);
}

TEST_F(MovementAICrowdTest, WalkersHeadingForTheSameSpotDoNotStack) {
	UseFlatNavMesh();
	std::vector<MovementAIComponent*> walkers;
	for (int i = 0; i < 4; i++) {
		walkers.push_back(MakeWalker(0x2010 + i, NiPoint3(-20.0f, 0.0f, -6.0f + 4.0f * i)));
	}
	for (auto* const walker : walkers) walker->SetDestination(NiPoint3(15.0f, 0.0f, 0.0f));
	Tick(15.0f);
	for (size_t i = 0; i < walkers.size(); i++) {
		EXPECT_TRUE(walkers[i]->AtFinalWaypoint());
		for (size_t j = i + 1; j < walkers.size(); j++) {
			// Radius 1 each: kept apart, less a little overlap the crowd allows
			EXPECT_GT(Distance2D(walkers[i]->GetParent()->GetPosition(), walkers[j]->GetParent()->GetPosition()), 1.5f);
		}
	}
}

TEST_F(MovementAICrowdTest, WalkerSteersRoundAStandingOne) {
	UseFlatNavMesh();
	auto* const standing = MakeWalker(0x2020, NiPoint3Constant::ZERO);
	auto* const walker = MakeWalker(0x2021, NiPoint3(-10.0f, 0.0f, 0.0f));
	walker->SetDestination(NiPoint3(10.0f, 0.0f, 0.0f));
	float closest = 100.0f;
	Tick(8.0f, [&]() {
		closest = std::min(closest, Distance2D(standing->GetParent()->GetPosition(), walker->GetParent()->GetPosition()));
		});
	EXPECT_GT(closest, 1.5f);
	// The standing one was not pushed off its spot
	EXPECT_EQ(standing->GetParent()->GetPosition(), NiPoint3Constant::ZERO);
	EXPECT_TRUE(walker->AtFinalWaypoint());
	EXPECT_LT(Distance2D(walker->GetParent()->GetPosition(), NiPoint3(10.0f, 0.0f, 0.0f)), 0.6f);
}

TEST_F(MovementAICrowdTest, StopHaltsTheAgent) {
	UseFlatNavMesh();
	auto* const movement = MakeWalker(0x2030, NiPoint3(-10.0f, 0.0f, 0.0f));
	movement->SetDestination(NiPoint3(10.0f, 0.0f, 0.0f));
	Tick(1.0f);
	movement->Stop();
	EXPECT_TRUE(movement->AtFinalWaypoint());
	const auto stoppedAt = movement->GetParent()->GetPosition();
	Tick(1.0f);
	EXPECT_EQ(movement->GetParent()->GetPosition(), stoppedAt);
	EXPECT_LT(Distance2D(dpWorld::GetNavMesh()->GetAgentPosition(movement->GetCrowdAgent()), stoppedAt), 0.11f);
}

TEST_F(MovementAICrowdTest, PauseHoldsTheWalkAndResumeGoesOn) {
	UseFlatNavMesh();
	auto* const movement = MakeWalker(0x2031, NiPoint3(-10.0f, 0.0f, 0.0f));
	movement->SetDestination(NiPoint3(10.0f, 0.0f, 0.0f));
	Tick(1.0f);
	movement->Pause();
	const auto heldAt = movement->GetParent()->GetPosition();
	Tick(1.0f);
	EXPECT_EQ(movement->GetParent()->GetPosition(), heldAt);
	movement->Resume();
	Tick(6.0f);
	EXPECT_TRUE(movement->AtFinalWaypoint());
	EXPECT_LT(Distance2D(movement->GetParent()->GetPosition(), NiPoint3(10.0f, 0.0f, 0.0f)), 0.6f);
}

TEST_F(MovementAICrowdTest, HaltDistanceStopsShort) {
	UseFlatNavMesh();
	auto* const movement = MakeWalker(0x2032, NiPoint3(-10.0f, 0.0f, 0.0f));
	movement->SetHaltDistance(4.0f);
	movement->SetDestination(NiPoint3(10.0f, 0.0f, 0.0f));
	Tick(6.0f);
	EXPECT_TRUE(movement->AtFinalWaypoint());
	const float distance = Distance2D(movement->GetParent()->GetPosition(), NiPoint3(10.0f, 0.0f, 0.0f));
	EXPECT_LT(distance, 4.0f);
	EXPECT_GT(distance, 3.0f);
}

TEST_F(MovementAICrowdTest, LevelPathIsWalkedThroughTheCrowd) {
	UseFlatNavMesh();
	Path path{};
	path.pathName = "CrowdPath";
	path.pathType = PathType::Movement;
	path.pathBehavior = PathBehavior::Once;
	for (int i = 0; i < 3; i++) path.pathWaypoints.emplace_back().position = NiPoint3(-10.0f + 10.0f * i, 0.0f, 5.0f * (i % 2));
	path.waypointCount = 3;
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	auto* const movement = MakeWalker(0x2033, NiPoint3(-15.0f, 0.0f, 0.0f));
	std::vector<uint32_t> reached;
	movement->AddWaypointReachedCallback([&reached](const uint32_t waypoint) { reached.push_back(waypoint); });
	movement->SetPath(Game::zoneManager->GetZone()->GetPath("CrowdPath"));
	ASSERT_GE(movement->GetCrowdAgent(), 0);
	Tick(15.0f);
	EXPECT_EQ(reached, (std::vector<uint32_t>{ 0, 1, 2 }));
	EXPECT_LT(Distance2D(movement->GetParent()->GetPosition(), NiPoint3(10.0f, 0.0f, 0.0f)), 0.6f);
}

TEST_F(MovementAICrowdTest, KnockbackLeavesTheCrowdAndTheAgentFollows) {
	UseFlatNavMesh();
	auto* const movement = MakeWalker(0x2034, NiPoint3Constant::ZERO);
	movement->SetDestination(NiPoint3(10.0f, 0.0f, 0.0f));
	Tick(0.5f);
	movement->Knockback(NiPoint3(0.0f, 5.0f, 8.0f));
	EXPECT_TRUE(movement->IsKnockedBack());
	Tick(3.0f);
	EXPECT_FALSE(movement->IsKnockedBack());
	// Thrown along z, the walk forgotten: it stands where it landed, its agent with it
	const auto landed = movement->GetParent()->GetPosition();
	EXPECT_GT(landed.z, 2.0f);
	EXPECT_LT(Distance2D(dpWorld::GetNavMesh()->GetAgentPosition(movement->GetCrowdAgent()), landed), 0.11f);
}

// A lone walk sends the clients about what the walk alone did: no packet per frame
TEST_F(MovementAICrowdTest, LoneWalkSendsAboutWhatItDidAlone) {
	const auto countSends = [this](const bool withCrowd, const LWOOBJID id) {
		UseFlatNavMesh(withCrowd);
		auto* const movement = MakeWalker(id, NiPoint3(-20.0f, 0.0f, 0.0f));
		auto* const entity = movement->GetParent();
		entity->SetNetworkId(static_cast<uint16_t>(id & 0xff));
		movement->Run(FRAME);
		Game::entityManager->TakeQueuedSerialization(entity->GetObjectID());
		movement->SetDestination(NiPoint3(20.0f, 0.0f, 0.0f));
		int sends = 0;
		Tick(10.0f, [&]() {
			if (Game::entityManager->TakeQueuedSerialization(entity->GetObjectID())) sends++;
			});
		EXPECT_TRUE(movement->AtFinalWaypoint());
		entities.clear();
		return sends;
	};
	const int alone = countSends(false, 0x2040);
	const int crowd = countSends(true, 0x2041);
	EXPECT_GE(alone, 1);
	EXPECT_GE(crowd, 2); // the start and the arrival
	EXPECT_LE(crowd, alone + 1);
}

// The update the clients get after a crowd step: the agent's position and velocity, in the physics' usual frame
TEST_F(MovementAICrowdTest, ReplicaUpdateCarriesTheAgentsPositionAndVelocity) {
	UseFlatNavMesh();
	auto* const movement = MakeWalker(0x2042, NiPoint3(-20.0f, 0.0f, 0.0f));
	auto* const physics = movement->GetParent()->GetComponent<ControllablePhysicsComponent>();
	{
		// Construction clears nothing; one update clears the dirty flags
		RakNet::BitStream flush;
		physics->Serialize(flush, false);
	}
	movement->SetDestination(NiPoint3(20.0f, 0.0f, 0.0f));
	Tick(1.0f);
	const auto agentPosition = dpWorld::GetNavMesh()->GetAgentPosition(movement->GetCrowdAgent());
	const auto agentVelocity = dpWorld::GetNavMesh()->GetAgentVelocity(movement->GetCrowdAgent());
	ASSERT_GT(agentVelocity.x, 4.0f);

	RakNet::BitStream actual;
	physics->Serialize(actual, false);

	const auto& rotation = physics->GetRotation();
	RakNet::BitStream expected;
	expected.Write0(); // cheats
	expected.Write0(); // equipped item info
	expected.Write0(); // bubble
	expected.Write1(); // position
	expected.Write(agentPosition.x);
	expected.Write(agentPosition.y);
	expected.Write(agentPosition.z);
	expected.Write(rotation.x);
	expected.Write(rotation.y);
	expected.Write(rotation.z);
	expected.Write(rotation.w);
	expected.Write(physics->GetIsOnGround());
	expected.Write(physics->GetIsOnRail());
	expected.Write1(); // velocity
	expected.Write(agentVelocity.x);
	expected.Write(agentVelocity.y);
	expected.Write(agentVelocity.z);
	expected.Write0(); // angular velocity
	expected.Write0(); // local space
	expected.Write0(); // teleporting

	ASSERT_EQ(actual.GetNumberOfBitsUsed(), expected.GetNumberOfBitsUsed());
	EXPECT_EQ(std::vector<uint8_t>(actual.GetData(), actual.GetData() + actual.GetNumberOfBytesUsed()),
		std::vector<uint8_t>(expected.GetData(), expected.GetData() + expected.GetNumberOfBytesUsed()));
	// Facing where it walks (+x)
	EXPECT_LT(std::abs(rotation.w), 0.99f);
}

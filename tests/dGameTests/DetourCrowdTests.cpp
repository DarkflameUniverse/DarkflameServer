#include <gtest/gtest.h>

#include "NavMeshTestUtils.h"
#include "NiPoint3.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {
	float Distance2D(const NiPoint3& a, const NiPoint3& b) {
		const float dx = a.x - b.x;
		const float dz = a.z - b.z;
		return std::sqrt(dx * dx + dz * dz);
	}

	void Step(dNavMesh& navMesh, const float seconds) {
		for (float time = 0.0f; time < seconds; time += 0.05f) navMesh.UpdateCrowd(0.05f);
	}

	dNavAgentParams Params(const float speed = 5.0f, const float radius = 0.5f) {
		dNavAgentParams params;
		params.radius = radius;
		params.height = 2.0f;
		params.maxSpeed = speed;
		params.maxAcceleration = speed * 8.0f;
		return params;
	}
}

TEST(DetourCrowdTests, NoCrowdWithoutANavmesh) {
	dNavMesh navMesh(nullptr);
	EXPECT_FALSE(navMesh.IsNavmeshLoaded());
	EXPECT_FALSE(navMesh.InitCrowd());
	EXPECT_FALSE(navMesh.HasCrowd());
	EXPECT_EQ(navMesh.AddAgent(NiPoint3Constant::ZERO, Params()), -1);
	navMesh.UpdateCrowd(0.05f);
	EXPECT_EQ(navMesh.GetCrowdAgentCount(), 0);
}

TEST(DetourCrowdTests, NoCrowdUntilMade) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh(50.0f, false);
	ASSERT_TRUE(navMesh->IsNavmeshLoaded());
	EXPECT_FALSE(navMesh->HasCrowd());
	EXPECT_EQ(navMesh->AddAgent(NiPoint3Constant::ZERO, Params()), -1);
	EXPECT_TRUE(navMesh->InitCrowd());
	EXPECT_TRUE(navMesh->HasCrowd());
}

TEST(DetourCrowdTests, AgentIsPlacedOnTheNavmesh) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	// Placed from above, within the paths' search reach
	const auto agent = navMesh->AddAgent(NiPoint3(3.0f, 20.0f, 4.0f), Params());
	ASSERT_GE(agent, 0);
	EXPECT_TRUE(navMesh->IsAgentActive(agent));
	EXPECT_EQ(navMesh->GetCrowdAgentCount(), 1);
	const auto pos = navMesh->GetAgentPosition(agent);
	EXPECT_NEAR(pos.x, 3.0f, 0.01f);
	EXPECT_NEAR(pos.y, 0.0f, 0.01f);
	EXPECT_NEAR(pos.z, 4.0f, 0.01f);
}

TEST(DetourCrowdTests, AgentOffTheNavmeshIsNotAdded) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	EXPECT_EQ(navMesh->AddAgent(NiPoint3(500.0f, 0.0f, 500.0f), Params()), -1);
	EXPECT_EQ(navMesh->GetCrowdAgentCount(), 0);
}

TEST(DetourCrowdTests, AgentWalksToItsTarget) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	const auto agent = navMesh->AddAgent(NiPoint3(-20.0f, 0.0f, 0.0f), Params(5.0f));
	ASSERT_GE(agent, 0);
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, NiPoint3(20.0f, 0.0f, 0.0f)));

	Step(*navMesh, 1.0f);
	const auto moving = navMesh->GetAgentVelocity(agent);
	EXPECT_GT(moving.x, 4.0f);
	EXPECT_LE(moving.Length(), 5.0f + 0.01f);
	// Never faster than its speed: at most 5 units in the second
	EXPECT_LE(navMesh->GetAgentPosition(agent).x, -14.5f);

	Step(*navMesh, 12.0f);
	EXPECT_LT(Distance2D(navMesh->GetAgentPosition(agent), NiPoint3(20.0f, 0.0f, 0.0f)), 0.5f);
}

TEST(DetourCrowdTests, TargetOffTheNavmeshIsRefused) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	const auto agent = navMesh->AddAgent(NiPoint3Constant::ZERO, Params());
	ASSERT_GE(agent, 0);
	EXPECT_FALSE(navMesh->SetAgentTarget(agent, NiPoint3(500.0f, 0.0f, 500.0f)));
}

TEST(DetourCrowdTests, VelocityModeKeepsItsSpeed) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	const auto agent = navMesh->AddAgent(NiPoint3Constant::ZERO, Params(5.0f));
	ASSERT_GE(agent, 0);
	ASSERT_TRUE(navMesh->SetAgentVelocity(agent, NiPoint3(0.0f, 0.0f, 5.0f)));
	Step(*navMesh, 2.0f);
	EXPECT_NEAR(navMesh->GetAgentVelocity(agent).z, 5.0f, 0.05f);
	EXPECT_GT(navMesh->GetAgentPosition(agent).z, 8.0f);
}

TEST(DetourCrowdTests, StoppedAgentStands) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	const auto agent = navMesh->AddAgent(NiPoint3Constant::ZERO, Params(5.0f));
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, NiPoint3(30.0f, 0.0f, 0.0f)));
	Step(*navMesh, 1.0f);
	navMesh->StopAgent(agent);
	const auto stoppedAt = navMesh->GetAgentPosition(agent);
	EXPECT_EQ(navMesh->GetAgentVelocity(agent), NiPoint3Constant::ZERO);
	Step(*navMesh, 1.0f);
	EXPECT_LT(Distance2D(navMesh->GetAgentPosition(agent), stoppedAt), 0.01f);
}

TEST(DetourCrowdTests, TeleportMovesTheAgentAndStopsIt) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	const auto agent = navMesh->AddAgent(NiPoint3Constant::ZERO, Params());
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, NiPoint3(30.0f, 0.0f, 0.0f)));
	Step(*navMesh, 0.5f);
	ASSERT_TRUE(navMesh->TeleportAgent(agent, NiPoint3(-10.0f, 5.0f, 10.0f)));
	EXPECT_LT(Distance2D(navMesh->GetAgentPosition(agent), NiPoint3(-10.0f, 0.0f, 10.0f)), 0.01f);
	Step(*navMesh, 1.0f);
	// No target any more
	EXPECT_LT(Distance2D(navMesh->GetAgentPosition(agent), NiPoint3(-10.0f, 0.0f, 10.0f)), 0.01f);
	EXPECT_EQ(navMesh->GetCrowdAgentCount(), 1);
}

TEST(DetourCrowdTests, RemovedAgentIsGoneAndItsSlotReused) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	const auto first = navMesh->AddAgent(NiPoint3Constant::ZERO, Params());
	const auto second = navMesh->AddAgent(NiPoint3(5.0f, 0.0f, 0.0f), Params());
	ASSERT_GE(first, 0);
	ASSERT_GE(second, 0);
	EXPECT_NE(first, second);
	navMesh->RemoveAgent(first);
	EXPECT_FALSE(navMesh->IsAgentActive(first));
	EXPECT_TRUE(navMesh->IsAgentActive(second));
	EXPECT_EQ(navMesh->GetCrowdAgentCount(), 1);
	EXPECT_FALSE(navMesh->SetAgentTarget(first, NiPoint3(10.0f, 0.0f, 0.0f)));
	// Removing twice does nothing
	navMesh->RemoveAgent(first);
	EXPECT_EQ(navMesh->AddAgent(NiPoint3(-5.0f, 0.0f, 0.0f), Params()), first);
}

TEST(DetourCrowdTests, FullCrowdAddsNoMore) {
	auto navMesh = std::make_unique<dNavMesh>(NavMeshTestUtils::MakeFlatMesh());
	ASSERT_TRUE(navMesh->InitCrowd(2));
	EXPECT_GE(navMesh->AddAgent(NiPoint3(0.0f, 0.0f, 0.0f), Params()), 0);
	EXPECT_GE(navMesh->AddAgent(NiPoint3(5.0f, 0.0f, 0.0f), Params()), 0);
	EXPECT_EQ(navMesh->AddAgent(NiPoint3(10.0f, 0.0f, 0.0f), Params()), -1);
}

TEST(DetourCrowdTests, AgentsHeadingForTheSameSpotDoNotStack) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	std::vector<int32_t> agents;
	for (int i = 0; i < 4; i++) {
		const auto agent = navMesh->AddAgent(NiPoint3(-20.0f, 0.0f, -6.0f + 4.0f * i), Params(5.0f, 1.0f));
		ASSERT_GE(agent, 0);
		ASSERT_TRUE(navMesh->SetAgentTarget(agent, NiPoint3(20.0f, 0.0f, 0.0f)));
		agents.push_back(agent);
	}
	Step(*navMesh, 15.0f);
	for (size_t i = 0; i < agents.size(); i++) {
		for (size_t j = i + 1; j < agents.size(); j++) {
			// Two radii apart, less a little overlap the crowd allows
			EXPECT_GT(Distance2D(navMesh->GetAgentPosition(agents[i]), navMesh->GetAgentPosition(agents[j])), 1.5f);
		}
	}
}

TEST(DetourCrowdTests, AgentsWalkingHeadOnPassEachOther) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	const auto left = navMesh->AddAgent(NiPoint3(-15.0f, 0.0f, 0.0f), Params(5.0f, 1.0f));
	const auto right = navMesh->AddAgent(NiPoint3(15.0f, 0.0f, 0.0f), Params(5.0f, 1.0f));
	ASSERT_TRUE(navMesh->SetAgentTarget(left, NiPoint3(15.0f, 0.0f, 0.0f)));
	ASSERT_TRUE(navMesh->SetAgentTarget(right, NiPoint3(-15.0f, 0.0f, 0.0f)));
	float closest = 100.0f;
	for (float time = 0.0f; time < 12.0f; time += 0.05f) {
		navMesh->UpdateCrowd(0.05f);
		closest = std::min(closest, Distance2D(navMesh->GetAgentPosition(left), navMesh->GetAgentPosition(right)));
	}
	EXPECT_GT(closest, 1.5f);
	EXPECT_LT(Distance2D(navMesh->GetAgentPosition(left), NiPoint3(15.0f, 0.0f, 0.0f)), 1.0f);
	EXPECT_LT(Distance2D(navMesh->GetAgentPosition(right), NiPoint3(-15.0f, 0.0f, 0.0f)), 1.0f);
}

TEST(DetourCrowdTests, ParamsChangeTheSpeed) {
	auto navMesh = NavMeshTestUtils::MakeFlatNavMesh();
	const auto agent = navMesh->AddAgent(NiPoint3(-20.0f, 0.0f, 0.0f), Params(5.0f));
	ASSERT_TRUE(navMesh->SetAgentTarget(agent, NiPoint3(40.0f, 0.0f, 0.0f)));
	navMesh->SetAgentParams(agent, Params(2.0f));
	Step(*navMesh, 1.0f);
	EXPECT_NEAR(navMesh->GetAgentVelocity(agent).Length(), 2.0f, 0.05f);
}

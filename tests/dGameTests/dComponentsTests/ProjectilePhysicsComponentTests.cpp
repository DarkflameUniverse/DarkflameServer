#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "Entity.h"
#include "MovementMessages.h"
#include "ProjectilePhysicsComponent.h"

class ProjectilePhysicsTest : public GameDependenciesTest {
protected:
	std::unique_ptr<Entity> entity;
	ProjectilePhysicsComponent* projectile{};
	void SetUp() override {
		SetUpDependencies();
		entity = std::make_unique<Entity>(15, GameDependenciesTest::info);
		entity->SetPosition(NiPoint3(1.0f, 2.0f, 3.0f));
		projectile = entity->AddComponent<ProjectilePhysicsComponent>(1);
	}

	void TearDown() override {
		entity.reset();
		TearDownDependencies();
	}

	static void ExpectPoint(RakNet::BitStream& stream, const NiPoint3& expected) {
		NiPoint3 point;
		ASSERT_TRUE(stream.Read(point.x));
		ASSERT_TRUE(stream.Read(point.y));
		ASSERT_TRUE(stream.Read(point.z));
		EXPECT_EQ(point, expected);
	}

	// Reads one serialization as the client does and checks it
	void ExpectFlight(RakNet::BitStream& stream, const LWOOBJID owner, const int32_t type, const NiPoint3& velocity, const LWOOBJID target, const float radius) {
		bool dirty{};
		ASSERT_TRUE(stream.Read(dirty));
		ASSERT_TRUE(dirty);
		ExpectPoint(stream, entity->GetPosition());
		const auto rotation = entity->GetRotation();
		float x{}, y{}, z{}, w{};
		ASSERT_TRUE(stream.Read(x));
		ASSERT_TRUE(stream.Read(y));
		ASSERT_TRUE(stream.Read(z));
		ASSERT_TRUE(stream.Read(w));
		EXPECT_EQ(x, rotation.x);
		EXPECT_EQ(y, rotation.y);
		EXPECT_EQ(z, rotation.z);
		EXPECT_EQ(w, rotation.w);
		LWOOBJID readOwner{};
		ASSERT_TRUE(stream.Read(readOwner));
		EXPECT_EQ(readOwner, owner);
		int32_t readType{};
		ASSERT_TRUE(stream.Read(readType));
		EXPECT_EQ(readType, type);
		ExpectPoint(stream, velocity);
		ExpectPoint(stream, entity->GetPosition());
		ExpectPoint(stream, velocity);
		LWOOBJID readTarget{};
		ASSERT_TRUE(stream.Read(readTarget));
		EXPECT_EQ(readTarget, target);
		if (target != LWOOBJID_EMPTY) {
			float readRadius{};
			ASSERT_TRUE(stream.Read(readRadius));
			EXPECT_EQ(readRadius, radius);
		}
		EXPECT_EQ(stream.GetNumberOfUnreadBits(), 0u);
	}
};

TEST_F(ProjectilePhysicsTest, ConstructionWritesTheFlightWithoutATarget) {
	RakNet::BitStream stream;
	projectile->Serialize(stream, true);
	ExpectFlight(stream, LWOOBJID_EMPTY, 0, NiPoint3Constant::ZERO, LWOOBJID_EMPTY, 0.0f);
}

TEST_F(ProjectilePhysicsTest, SetProjectileParamsIsSentOnceThenClean) {
	GameMessages::SetProjectileParams params;
	params.owner = 1152921504606847072;
	params.initVel = NiPoint3(0.0f, 4.0f, 3.0f);
	params.iProjectileType = 1;
	params.fLifeTime = 10.0f;
	entity->HandleMsg(params);
	EXPECT_EQ(projectile->GetLifeTime(), 10.0f);

	RakNet::BitStream stream;
	projectile->Serialize(stream, false);
	ExpectFlight(stream, params.owner, 1, params.initVel, LWOOBJID_EMPTY, 0.0f);

	RakNet::BitStream clean;
	projectile->Serialize(clean, false);
	EXPECT_EQ(clean.GetNumberOfBitsUsed(), 1u);
}

TEST_F(ProjectilePhysicsTest, ATargetAddsTheTrackingRadius) {
	projectile->SetTarget(1152921504606847073, ProjectilePhysicsComponent::DEFAULT_TRACKING_RADIUS);
	RakNet::BitStream stream;
	projectile->Serialize(stream, false);
	ExpectFlight(stream, LWOOBJID_EMPTY, 0, NiPoint3Constant::ZERO, 1152921504606847073, 5.0f);
}

TEST_F(ProjectilePhysicsTest, OrientToVelocityTurnsTheObject) {
	GameMessages::SetProjectileParams params;
	params.initVel = NiPoint3(10.0f, 0.0f, 0.0f);
	params.bOrientToVelocity = true;
	entity->HandleMsg(params);
	const auto forward = QuatUtils::Forward(entity->GetRotation());
	EXPECT_NEAR(forward.x, 1.0f, 1e-4f);
	EXPECT_NEAR(forward.z, 0.0f, 1e-4f);
}

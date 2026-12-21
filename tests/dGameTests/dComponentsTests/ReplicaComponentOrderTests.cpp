#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BitStream.h"
#include "GameMessages.h"
#include "BouncerComponent.h"
#include "Entity.h"
#include "MovingPlatformComponent.h"
#include "ScriptedActivityComponent.h"
#include "eReplicaPacketType.h"

class ReplicaComponentOrderTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }

	std::unique_ptr<Entity> MakeEntity(const LWOOBJID id) {
		auto entity = std::make_unique<Entity>(id, info);
		entity->AddComponent<ScriptedActivityComponent>(0);
		entity->AddComponent<MovingPlatformComponent>(-1, "");
		entity->AddComponent<BouncerComponent>(-1);
		return entity;
	}
};

// The client reads the scripted activity, then the moving platform, then the bouncer (the NJ spinner traps have an
// activity and a platform)
TEST_F(ReplicaComponentOrderTest, MovingPlatformAfterScriptedActivityBeforeBouncer) {
	auto written = MakeEntity(15);
	RakNet::BitStream actual;
	written->WriteComponents(actual, eReplicaPacketType::CONSTRUCTION);

	auto expectedEntity = MakeEntity(16);
	RakNet::BitStream expected;
	expectedEntity->GetComponent<ScriptedActivityComponent>()->Serialize(expected, true);
	expectedEntity->GetComponent<MovingPlatformComponent>()->Serialize(expected, true);
	expectedEntity->GetComponent<BouncerComponent>()->Serialize(expected, true);
	// The BBB component's bit that ends every object
	expected.Write0();

	ASSERT_EQ(actual.GetNumberOfBitsUsed(), expected.GetNumberOfBitsUsed());
	EXPECT_EQ(0, memcmp(actual.GetData(), expected.GetData(), expected.GetNumberOfBytesUsed()));
}

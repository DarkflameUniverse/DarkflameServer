#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "Entity.h"
#include "PetControlComponent.h"
#include "PlayerPetTamingComponent.h"
#include "eReplicaComponentType.h"

// The player's pet components: the client's own player has them (types 87 and 34), and nothing of them is in a construction
class PlayerPetComponentsTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(PlayerPetComponentsTests, TheComponentsAreTheClientsTypesAndSendNothing) {
	EXPECT_EQ(static_cast<uint32_t>(PlayerPetTamingComponent::ComponentType), 87u);
	EXPECT_EQ(static_cast<uint32_t>(PetControlComponent::ComponentType), 34u);

	Entity player(0x1000000000000001LL, info);
	auto* const taming = player.AddComponent<PlayerPetTamingComponent>(-1);
	auto* const control = player.AddComponent<PetControlComponent>(-1);
	EXPECT_EQ(player.GetComponent<PlayerPetTamingComponent>(), taming);
	EXPECT_EQ(player.GetComponent<PetControlComponent>(), control);

	for (auto* const component : { static_cast<Component*>(taming), static_cast<Component*>(control) }) {
		RakNet::BitStream bitStream;
		component->Serialize(bitStream, true);
		EXPECT_EQ(bitStream.GetNumberOfBitsUsed(), 0u);
	}
}

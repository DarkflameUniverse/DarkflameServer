#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "Entity.h"
#include "TradeComponent.h"
#include "eReplicaComponentType.h"

// The player's trade component: the client's own player has it (type 94), and nothing of it is in a construction
class TradeComponentTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(TradeComponentTests, TheComponentIsTheClientsTypeAndSendsNothing) {
	EXPECT_EQ(static_cast<uint32_t>(TradeComponent::ComponentType), 94u);

	Entity player(0x1000000000000001LL, info);
	auto* const trade = player.AddComponent<TradeComponent>(-1);
	EXPECT_EQ(player.GetComponent<TradeComponent>(), trade);

	RakNet::BitStream bitStream;
	trade->Serialize(bitStream, true);
	EXPECT_EQ(bitStream.GetNumberOfBitsUsed(), 0u);
}

// Whether a player flies is the jetpack mode of its controllable physics: the GM /fly command turns it on and off
// from that, also after something else (a race, a mount) ended it.
#include "GameDependencies.h"

#include "ControllablePhysicsComponent.h"
#include "Entity.h"
#include "GMGreaterThanZeroCommands.h"
#include "GameMessages.h"
#include "MessageType/Game.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>

using namespace GameMessageTestUtils;

class JetpackFlyingTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(JetpackFlyingTests, FlyTogglesTheJetpackMode) {
	Entity player(0x1000000000000011LL, info);
	auto* const physics = player.AddComponent<ControllablePhysicsComponent>(-1);
	auto* const server = static_cast<dServerMock*>(Game::server);

	GMGreaterThanZeroCommands::Fly(&player, UNASSIGNED_SYSTEM_ADDRESS, "");
	EXPECT_TRUE(physics->GetInJetpackMode());
	GMGreaterThanZeroCommands::Fly(&player, UNASSIGNED_SYSTEM_ADDRESS, "");
	EXPECT_FALSE(physics->GetInJetpackMode());
	EXPECT_EQ(SentGameMessageIds(server->GetSentPackets()), (std::vector<MessageType::Game>{ MessageType::Game::SET_JET_PACK_MODE, MessageType::Game::SET_JET_PACK_MODE }));
}

// A race or a mount ended the jetpack: the next /fly turns it on again (it used to need two)
TEST_F(JetpackFlyingTests, FlyAfterTheJetpackWasEndedElsewhere) {
	Entity player(0x1000000000000012LL, info);
	auto* const physics = player.AddComponent<ControllablePhysicsComponent>(-1);
	GMGreaterThanZeroCommands::Fly(&player, UNASSIGNED_SYSTEM_ADDRESS, "");
	physics->SetJetPackMode(false, 0, false);
	GMGreaterThanZeroCommands::Fly(&player, UNASSIGNED_SYSTEM_ADDRESS, "2");
	EXPECT_TRUE(physics->GetInJetpackMode());
}

// An object without controllable physics cannot fly
TEST_F(JetpackFlyingTests, FlyWithoutPhysicsDoesNothing) {
	Entity bare(0x1000000000000013LL, info);
	GMGreaterThanZeroCommands::Fly(&bare, UNASSIGNED_SYSTEM_ADDRESS, "");
	EXPECT_TRUE(static_cast<dServerMock*>(Game::server)->GetSentPackets().empty());
}

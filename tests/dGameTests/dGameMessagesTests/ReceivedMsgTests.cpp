#include "ReceivedMsg.h"
#include "ObjectMessages.h"
#include "PlayerMessages.h"
#include "GameDependencies.h"
#include "GameMessageTestUtils.h"
#include "Entity.h"

#include <gtest/gtest.h>

// A message a client sends, handled by the target object's registered handlers (Received)
namespace {
	// A message with its own local event type (RequestUseEvent) can be received as that event
	static_assert(std::is_base_of_v<GameMessages::RequestUse, GameMessages::Received<GameMessages::RequestUse, GameMessages::RequestUseEvent>>);
	using TooltipEvent = GameMessages::NetGameMsgEvent<GameMessages::SetTooltipFlag>;
}

class ReceivedMsgTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

TEST_F(ReceivedMsgTests, ReachesEveryHandlerOfTheTargetInRegistrationOrder) {
	auto entity = std::make_unique<Entity>(15, info);

	std::vector<int32_t> seen;
	SystemAddress seenAddress = UNASSIGNED_SYSTEM_ADDRESS;
	bool fromClient = false;
	Entity* sender = entity.get();
	entity->RegisterMsg(MessageType::Game::SET_TOOLTIP_FLAG, [&](GameMessages::GameMsg& msg) {
		auto& event = static_cast<TooltipEvent&>(msg);
		seen.push_back(event.msg.iToolTip);
		seenAddress = event.sysAddr;
		fromClient = event.IsFromClient();
		sender = event.sender;
		return true;
		});
	entity->RegisterMsg(MessageType::Game::SET_TOOLTIP_FLAG, [&](GameMessages::GameMsg& msg) {
		seen.push_back(-static_cast<TooltipEvent&>(msg).msg.iToolTip);
		return false;
		});

	GameMessages::Received<GameMessages::SetTooltipFlag> received;
	received.target = 15;
	received.iToolTip = 7;
	const auto address = GameMessageTestUtils::ClientAddress();
	const auto sent = PacketTestUtils::Capture([&] { received.Handle(*entity, address); });

	EXPECT_TRUE(sent.empty()); // handling it sent nothing on its own
	EXPECT_EQ(seen, (std::vector<int32_t>{ 7, -7 }));
	EXPECT_EQ(seenAddress, address);
	EXPECT_TRUE(fromClient);
	EXPECT_EQ(sender, nullptr); // no player logged in from that address
}

TEST_F(ReceivedMsgTests, ServerInternalSendIsNotFromAClient) {
	auto entity = std::make_unique<Entity>(15, info);

	bool called = false;
	bool fromClient = true;
	entity->RegisterMsg(MessageType::Game::SET_TOOLTIP_FLAG, [&](GameMessages::GameMsg& msg) {
		called = true;
		fromClient = static_cast<TooltipEvent&>(msg).IsFromClient();
		return true;
		});

	GameMessages::SetTooltipFlag flag;
	TooltipEvent event(flag);
	EXPECT_TRUE(entity->HandleMsg(event));
	EXPECT_TRUE(called);
	EXPECT_FALSE(fromClient);
}

TEST_F(ReceivedMsgTests, NoHandlerIsHarmless) {
	auto entity = std::make_unique<Entity>(15, info);
	GameMessages::Received<GameMessages::SetTooltipFlag> received;
	const auto sent = PacketTestUtils::Capture([&] { received.Handle(*entity, GameMessageTestUtils::ClientAddress()); });
	EXPECT_TRUE(sent.empty());
}

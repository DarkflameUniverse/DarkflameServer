#include "ReceivedMsg.h"
#include "ObjectMessages.h"
#include "PlayerMessages.h"
#include "GameDependencies.h"
#include "GameMessageTestUtils.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "CDObjectsTable.h"
#include "Entity.h"
#include "EntityManager.h"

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

// A developer's request for an object's server info is answered by the object the report is for, whichever object the
// message is addressed to
class RequestServerObjectInfoTests : public GameDependenciesTest {
protected:
	static constexpr LOT TestLot = 90601;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDObjects object{};
		object.id = TestLot;
		CDClientManager::GetEntriesMutable<CDObjectsTable>().insert_or_assign(TestLot, object);
		CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>().insert_or_assign(static_cast<uint64_t>(TestLot), 0);
	}

	void TearDown() override { TearDownDependencies(); }

	std::unique_ptr<Entity> Make(const LWOOBJID id, int& reports) {
		EntityInfo testInfo = info;
		testInfo.lot = TestLot;
		auto entity = std::make_unique<Entity>(id, testInfo);
		entity->Initialize();
		entity->RegisterMsg(MessageType::Game::GET_OBJECT_REPORT_INFO, [&reports](GameMessages::GameMsg&) {
			++reports;
			return true;
			});
		Game::entityManager->_addEntity(entity.get());
		return entity;
	}
};

TEST_F(RequestServerObjectInfoTests, TheReportedObjectAnswers) {
	int addressed = 0;
	int reported = 0;
	auto toObject = Make(20, addressed);
	auto reportedObject = Make(21, reported);

	GameMessages::RequestServerObjectInfo request;
	request.targetForReport = 21;
	GameMessages::RequestServerObjectInfoEvent event(request);
	EXPECT_TRUE(toObject->HandleMsg(event));
	EXPECT_EQ(addressed, 0);
	EXPECT_EQ(reported, 1);

	request.targetForReport = 20;
	GameMessages::RequestServerObjectInfoEvent own(request);
	EXPECT_TRUE(toObject->HandleMsg(own));
	EXPECT_EQ(addressed, 1);
	EXPECT_EQ(reported, 1);

	request.targetForReport = 999;
	GameMessages::RequestServerObjectInfoEvent missing(request);
	EXPECT_FALSE(toObject->HandleMsg(missing));
	EXPECT_EQ(addressed, 1);
	Game::entityManager->_removeEntity(20);
	Game::entityManager->_removeEntity(21);
}

// It is a table message the dispatcher only lets developers send, and it reaches the same handler as a Received message
TEST_F(RequestServerObjectInfoTests, ReceivedReachesTheReportedObject) {
	int addressed = 0;
	int reported = 0;
	auto toObject = Make(20, addressed);
	auto reportedObject = Make(21, reported);

	GameMessages::Received<GameMessages::RequestServerObjectInfo> received;
	received.targetForReport = 21;
	received.Handle(*toObject, GameMessageTestUtils::ClientAddress());
	EXPECT_EQ(addressed, 0);
	EXPECT_EQ(reported, 1);
	Game::entityManager->_removeEntity(20);
	Game::entityManager->_removeEntity(21);
}

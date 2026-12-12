// Notification requests (a script's SendLuaNotificationRequest): a requester hears of the messages its target handles
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CppScripts.h"
#include "Entity.h"
#include "EntityManager.h"
#include "ScriptMessages.h"

namespace {
	class Listener : public CppScripts::Script {
	public:
		void OnNotification(Entity& self, Entity& target, GameMessages::GameMsg& msg) override {
			heard.push_back({ self.GetObjectID(), target.GetObjectID(), msg.msgId });
			if (cancelOnHear) target.CancelNotificationRequest(self.GetObjectID(), msg.msgId, this);
		}
		struct Heard {
			LWOOBJID self;
			LWOOBJID target;
			MessageType::Game msgId;
		};
		std::vector<Heard> heard;
		bool cancelOnHear = false;
	};
}

class NotificationRequestTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID REQUESTER = 0x1000000000000080LL;
	static constexpr LWOOBJID TARGET = 0x1000000000000081LL;
	std::unique_ptr<Entity> requester;
	std::unique_ptr<Entity> target;
	Listener listener;

	void SetUp() override {
		SetUpDependencies();
		requester = std::make_unique<Entity>(REQUESTER, info);
		target = std::make_unique<Entity>(TARGET, info);
		Game::entityManager->_addEntity(requester.get());
		Game::entityManager->_addEntity(target.get());
	}

	void TearDown() override {
		if (target) Game::entityManager->_removeEntity(TARGET);
		if (requester) Game::entityManager->_removeEntity(REQUESTER);
		target.reset();
		requester.reset();
		TearDownDependencies();
	}

	void Timer() {
		GameMessages::TimerDone timer;
		timer.name = "t";
		target->HandleMsg(timer);
	}
};

// The target handles the message (even with no handler of its own): the requester hears of it once
TEST_F(NotificationRequestTests, RequesterHearsOnce) {
	EXPECT_TRUE(target->AddNotificationRequest(REQUESTER, MessageType::Game::TIMER_DONE, &listener));
	// the same request again is ignored
	EXPECT_FALSE(target->AddNotificationRequest(REQUESTER, MessageType::Game::TIMER_DONE, &listener));
	EXPECT_EQ(target->GetNotificationRequestCount(), 1u);
	Timer();
	ASSERT_EQ(listener.heard.size(), 1u);
	EXPECT_EQ(listener.heard[0].self, REQUESTER);
	EXPECT_EQ(listener.heard[0].target, TARGET);
	EXPECT_EQ(listener.heard[0].msgId, MessageType::Game::TIMER_DONE);

	// another message is not passed on
	GameMessages::CollisionPhantom phantom;
	target->HandleMsg(phantom);
	EXPECT_EQ(listener.heard.size(), 1u);
}

TEST_F(NotificationRequestTests, CancelStopsIt) {
	target->AddNotificationRequest(REQUESTER, MessageType::Game::TIMER_DONE, &listener);
	target->CancelNotificationRequest(REQUESTER, MessageType::Game::TIMER_DONE, &listener);
	Timer();
	EXPECT_TRUE(listener.heard.empty());
	EXPECT_EQ(target->GetNotificationRequestCount(), 0u);
}

// A callback may cancel its own request while the target dispatches
TEST_F(NotificationRequestTests, CallbackMayCancel) {
	listener.cancelOnHear = true;
	target->AddNotificationRequest(REQUESTER, MessageType::Game::TIMER_DONE, &listener);
	Timer();
	Timer();
	EXPECT_EQ(listener.heard.size(), 1u);
}

// No notification outlives either object
TEST_F(NotificationRequestTests, RequesterGoneDropsItsRequests) {
	target->AddNotificationRequest(REQUESTER, MessageType::Game::TIMER_DONE, &listener);
	Game::entityManager->_removeEntity(REQUESTER);
	// the requester's destructor looks its targets up while it is still listed
	Game::entityManager->_addEntity(requester.get());
	requester.reset();
	Game::entityManager->_removeEntity(REQUESTER);
	EXPECT_EQ(target->GetNotificationRequestCount(), 0u);
	Timer();
	EXPECT_TRUE(listener.heard.empty());
}

TEST_F(NotificationRequestTests, TargetGoneIsForgotten) {
	target->AddNotificationRequest(REQUESTER, MessageType::Game::TIMER_DONE, &listener);
	target.reset();
	Game::entityManager->_removeEntity(TARGET);
	// a new object with the same ID has no requests
	target = std::make_unique<Entity>(TARGET, info);
	Game::entityManager->_addEntity(target.get());
	Timer();
	EXPECT_TRUE(listener.heard.empty());
}

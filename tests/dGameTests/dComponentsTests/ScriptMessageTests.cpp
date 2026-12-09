#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessageHandler.h"
#include "InvalidScript.h"
#include "ReceivedMsg.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// A converted script: declares the messages it handles
	class Registered : public CppScripts::Script {
	public:
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&Registered::OnTimerDone>();
			registrar.Register<&Registered::OnMessageBoxResponse>();
			registrar.Register<&Registered::OnFireEventServerSide>();
			registrar.Register<&Registered::OnNotifyObject>();
			registrar.Register<&Registered::OnDie>();
			registrar.Register<&Registered::OnObjectLoaded>();
		}
		void OnTimerDone(Entity* self, GameMessages::TimerDone& msg) { timers.push_back(msg.name); }
		void OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
			++boxes;
			boxSender = event.sender;
		}
		void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
			fireEvents.push_back(GeneralUtils::UTF16ToWTF8(event.msg.args));
			fireSender = event.sender;
			fireParam = event.msg.param1;
		}
		void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
			notifyName = event.msg.name;
			notifySender = event.sender;
			notifyParam = event.msg.param2;
		}
		void OnDie(Entity* self, GameMessages::DieEvent& event) { killer = event.sender; ++deaths; }
		// A message with no virtual hook, bound with self as a reference and a bool result
		bool OnObjectLoaded(Entity& self, GameMessages::ObjectLoaded& msg) { ++loaded; return true; }

		std::vector<std::string> timers;
		int boxes = 0;
		Entity* boxSender = nullptr;
		std::vector<std::string> fireEvents;
		Entity* fireSender = nullptr;
		int32_t fireParam = 0;
		std::u16string notifyName;
		Entity* notifySender = nullptr;
		int32_t notifyParam = 0;
		Entity* killer = nullptr;
		int deaths = 0;
		int loaded = 0;
		// Still a virtual hook: never called for a converted script's message
		void OnHit(Entity* self, Entity* attacker) override { ++legacyHits; }
		int legacyHits = 0;
	};

	// A script not converted: its virtual hooks are called (transitional)
	class Legacy : public CppScripts::Script {
	public:
		void OnTimerDone(Entity* self, std::string timerName) override { timers.push_back(timerName); }
		void OnMessageBoxResponse(Entity* self, Entity* sender, int32_t button, const std::u16string& identifier, const std::u16string& userData) override { ++boxes; }
		void OnHit(Entity* self, Entity* attacker) override { ++hits; }
		std::vector<std::string> timers;
		int boxes = 0;
		int hits = 0;
	};

	// A converted script deriving from a converted one: its own handler for a message replaces the parent's
	class Derived : public Registered {
	public:
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			Registered::RegisterMessages(registrar);
			registrar.Register<&Derived::OnTimerDone>();
		}
		void OnTimerDone(Entity* self, GameMessages::TimerDone& msg) { derivedTimers.push_back(msg.name); }
		std::vector<std::string> derivedTimers;
	};

	// A converted script on a parent not converted yet: the parent's hooks stay virtual
	class OnLegacyParent : public Legacy {
	public:
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			Legacy::RegisterMessages(registrar);
			registrar.Register<&OnLegacyParent::OnMessageBoxResponse>();
		}
		void OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) { ++ownBoxes; }
		int ownBoxes = 0;
	};

	// A script inheriting CppScripts::Script virtually (the mixins)
	class Mixin : public virtual CppScripts::Script {};
	class OnMixin : public Mixin {
	public:
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override { registrar.Register<&OnMixin::OnTimerDone>(); }
		void OnTimerDone(Entity* self, GameMessages::TimerDone& msg) { ++timers; }
		int timers = 0;
	};
}

// Scripts register the messages they handle (the client's script component Startup); a script not converted keeps its
// virtual hooks (transitional), and every server send to a script goes through the same messages
class ScriptMessageTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID OBJECT = 0x1000000000000030LL;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> object;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		info.lot = 0;
		object = std::make_unique<Entity>(OBJECT, info);
		Game::entityManager->_addEntity(player.get());
		Game::entityManager->_addEntity(object.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(OBJECT);
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		player.reset();
		object.reset();
		character.reset();
		TearDownDependencies();
	}

	ScriptComponent* Attach(CppScripts::Script& script) {
		auto* const component = object->AddComponent<ScriptComponent>(-1);
		component->SetScript(&script);
		return component;
	}

	// The player's client answers a box of the object (as Received delivers it)
	bool AnswerBox() {
		GameMessages::MessageBoxRespond msg;
		msg.target = OBJECT;
		msg.identifier = u"box";
		GameMessages::MessageBoxRespondEvent event(msg);
		event.sysAddr = ClientAddress();
		event.sender = player.get();
		return object->HandleMsg(event);
	}

	void Timer(const std::string& name) {
		GameMessages::TimerDone timer;
		timer.name = name;
		object->HandleMsg(timer);
	}
};

TEST_F(ScriptMessageTests, ConvertedScriptHearsItsMessages) {
	Registered script;
	auto* const component = Attach(script);
	EXPECT_FALSE(component->UsesLegacyHooks());
	EXPECT_TRUE(component->HandlesMessage(MessageType::Game::TIMER_DONE));
	EXPECT_FALSE(component->HandlesMessage(MessageType::Game::ON_HIT));

	Timer("a");
	EXPECT_EQ(script.timers, std::vector<std::string>{ "a" });

	// A message it did not register: its virtual hook is not called
	object->OnHit(player.get());
	EXPECT_EQ(script.legacyHits, 0);

	// A message with no virtual hook
	GameMessages::ObjectLoaded loaded;
	EXPECT_TRUE(object->HandleMsg(loaded));
	EXPECT_EQ(script.loaded, 1);
}

TEST_F(ScriptMessageTests, LegacyScriptKeepsItsVirtualHooks) {
	Legacy script;
	auto* const component = Attach(script);
	EXPECT_TRUE(component->UsesLegacyHooks());
	Timer("b");
	object->OnHit(player.get());
	EXPECT_EQ(script.timers, std::vector<std::string>{ "b" });
	EXPECT_EQ(script.hits, 1);
}

TEST_F(ScriptMessageTests, DerivedHandlerReplacesParents) {
	Derived script;
	Attach(script);
	Timer("c");
	EXPECT_TRUE(script.timers.empty());
	EXPECT_EQ(script.derivedTimers, std::vector<std::string>{ "c" });
}

TEST_F(ScriptMessageTests, ConvertedScriptOnLegacyParent) {
	OnLegacyParent script;
	auto* const component = Attach(script);
	EXPECT_TRUE(component->UsesLegacyHooks());
	EXPECT_TRUE(component->HandlesMessage(MessageType::Game::MESSAGE_BOX_RESPOND));
	// The parent's virtual hook for what the script did not register
	Timer("d");
	EXPECT_EQ(script.timers, std::vector<std::string>{ "d" });

	// Its own handler for what it did: the parent's virtual hook is not called
	EXPECT_TRUE(AnswerBox());
	EXPECT_EQ(script.ownBoxes, 1);
	EXPECT_EQ(script.boxes, 0);
}

TEST_F(ScriptMessageTests, VirtualScriptBase) {
	OnMixin script;
	Attach(script);
	Timer("e");
	EXPECT_EQ(script.timers, 1);
}

// One forwarder per message: setting a script again does not make it hear a message twice
TEST_F(ScriptMessageTests, OneForwarderPerMessage) {
	Registered script;
	auto* const component = Attach(script);
	component->SetScript(&script);
	component->Startup();
	Timer("f");
	EXPECT_EQ(script.timers.size(), 1u);

	// Another script set later hears only its own messages
	Legacy legacy;
	component->SetScript(&legacy);
	Timer("g");
	EXPECT_EQ(script.timers.size(), 1u);
	EXPECT_EQ(legacy.timers, std::vector<std::string>{ "g" });
}

// The invalid script handles nothing: no forwarder is registered for it
TEST_F(ScriptMessageTests, InvalidScriptRegistersNothing) {
	auto* const component = Attach(*CppScripts::GetInvalidScript());
	EXPECT_FALSE(component->UsesLegacyHooks());
	GameMessages::TimerDone timer;
	EXPECT_FALSE(object->HandleMsg(timer));
}

// A client's message the script component validates: the converted script hears it with the player that answered
TEST_F(ScriptMessageTests, ValidatedClientMessageReachesConvertedScript) {
	Registered script;
	Attach(script);
	EXPECT_TRUE(AnswerBox());
	EXPECT_EQ(script.boxes, 1);
	EXPECT_EQ(script.boxSender, player.get());
}

// Server sends: a FireEvent and a NotifyObject name the object that sent them, a death the killer
TEST_F(ScriptMessageTests, ServerSendsReachConvertedScript) {
	Registered script;
	Attach(script);
	object->OnFireEventServerSide(player.get(), "go", 7);
	EXPECT_EQ(script.fireEvents, std::vector<std::string>{ "go" });
	EXPECT_EQ(script.fireSender, player.get());
	EXPECT_EQ(script.fireParam, 7);

	object->NotifyObject(player.get(), "hello", 1, 2);
	EXPECT_EQ(script.notifyName, u"hello");
	EXPECT_EQ(script.notifySender, player.get());
	EXPECT_EQ(script.notifyParam, 2);

	// As Entity::Kill sends it
	GameMessages::DieEvent die;
	die.sender = player.get();
	object->HandleMsg(die);
	EXPECT_EQ(script.deaths, 1);
	EXPECT_EQ(script.killer, player.get());
}

// An object's timer running out reaches the script as TimerDone
TEST_F(ScriptMessageTests, TimerReachesScript) {
	Registered script;
	Attach(script);
	object->AddTimer("tick", 0.1f);
	// The first update starts the timer, the next one runs it out
	object->Update(0.0f);
	object->Update(0.2f);
	EXPECT_EQ(script.timers, std::vector<std::string>{ "tick" });
}

// The messages a script hears of through a forwarder are never read from a client: none is in the client table
TEST_F(ScriptMessageTests, ForwardedScriptMessagesAreNotClientMessages) {
	using enum MessageType::Game;
	for (const auto id : { TIMER_DONE, PROXIMITY_UPDATE, COLLISION_PHANTOM, OFF_COLLISION_PHANTOM, ON_HIT, HIT_OR_HEAL_RESULT,
		PLAYER_DIED, PLAYER_EXIT, REBUILD_START, ZONE_PROPERTY_MODEL_PLACED, ZONE_PROPERTY_MODEL_PICKED_UP,
		ZONE_PROPERTY_MODEL_REMOVED, ZONE_PROPERTY_MODEL_REMOVED_WHILE_EQUIPPED, ARRIVED_AT_DESIRED_WAYPOINT,
		PLATFORM_AT_LAST_WAYPOINT, DEPARTED, SKILL_EVENT_FIRED, CAST_SKILL, DIE, NOTIFY_OBJECT, REBUILD_NOTIFY_STATE,
		NOTIFY_PET_TAMING_MINIGAME, ZONE_LOADED_INFO, ACTIVITY_NOTIFY, CHILD_LOADED, OBJECT_LOADED }) {
		EXPECT_FALSE(ScriptComponent::IsOwnerForwarded(id)) << static_cast<int>(id);
		EXPECT_EQ(GameMessageHandler::CreateReceived(id), nullptr) << static_cast<int>(id);
	}
}

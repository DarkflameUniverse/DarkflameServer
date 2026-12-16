#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GhostComponent.h"
#include "LUTriggers.h"
#include "ObjectMessages.h"
#include "ReceivedMsg.h"
#include "RocketLaunchpadControlComponent.h"
#include "ScriptComponent.h"
#include "TriggerComponent.h"
#include "eTriggerCommandType.h"
#include "eTriggerEventType.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// Records the events its object's script hears
	class FireEventProbe final : public CppScripts::Script {
	public:
		int heard = 0;
		std::string lastArgs;
		Entity* lastSender{};
		int32_t lastParam1 = 0;
		int32_t lastParam3 = 0;
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&FireEventProbe::OnFireEventServerSide>();
		}
		void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
			++heard;
			lastArgs = GeneralUtils::UTF16ToWTF8(event.msg.args);
			lastSender = event.sender;
			lastParam1 = event.msg.param1;
			lastParam3 = event.msg.param3;
		}
	};
}

// A client's FireEventServerSide is handled by the object it is addressed to, through its one handler
// (Entity::MsgFireEventServerSide): the object's script hears of it, its custom event triggers do not.
class FireEventReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID OBJECT = 0x0000400000000040LL;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> object;
	std::unique_ptr<Character> character;
	std::unique_ptr<Character> otherCharacter;
	FireEventProbe script;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		info.lot = 1;
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		other = std::make_unique<Entity>(PLAYER + 1, info);
		otherCharacter = std::make_unique<Character>(2, nullptr);
		other->SetCharacter(otherCharacter.get());
		other->AddComponent<CharacterComponent>(-1, otherCharacter.get(), ClientAddress());
		info.lot = 999;
		object = std::make_unique<Entity>(OBJECT, info);
		object->Initialize();
		object->AddComponent<ScriptComponent>(-1)->SetScript(&script);
		// constructed for every client (not one ghosted by distance)
		object->SetIsGhostingCandidate(false);
		object->SetNetworkId(40);
		Game::entityManager->_addEntity(player.get());
		Game::entityManager->_addEntity(other.get());
		Game::entityManager->_addEntity(object.get());
	}

	void TearDown() override {
		Game::entityManager->_removeEntity(OBJECT);
		Game::entityManager->_removeEntity(PLAYER + 1);
		Game::entityManager->_removeEntity(PLAYER);
		player->SetCharacter(nullptr);
		other->SetCharacter(nullptr);
		object.reset();
		player.reset();
		other.reset();
		character.reset();
		otherCharacter.reset();
		TearDownDependencies();
	}

	static GameMessages::FireEventServerSide Event(const std::u16string& args, const LWOOBJID senderID) {
		GameMessages::FireEventServerSide msg;
		msg.args = args;
		msg.senderID = senderID;
		return msg;
	}

	// Delivers msg to `to` as the client playing `sender` sends it (nullptr: an address with no player), the way
	// Received does
	static bool Deliver(Entity& to, GameMessages::FireEventServerSide msg, Entity* const sender) {
		msg.target = to.GetObjectID();
		GameMessages::FireEventServerSideEvent event(msg);
		event.sysAddr = ClientAddress();
		event.sender = sender;
		return to.HandleMsg(event);
	}
};

TEST_F(FireEventReceivedTests, TheScriptHearsTheClientsEvent) {
	auto msg = Event(u"physicsReady", PLAYER);
	msg.param1 = 7;
	msg.param3 = 9;
	EXPECT_TRUE(Deliver(*object, msg, player.get()));
	EXPECT_EQ(script.heard, 1);
	EXPECT_EQ(script.lastArgs, "physicsReady");
	EXPECT_EQ(script.lastSender, player.get()); // the message's senderID
	EXPECT_EQ(script.lastParam1, 7);
	EXPECT_EQ(script.lastParam3, 9);
}

// An address with no player, and a send of the server's own (the server's FireEvents go to OnFireEventServerSide),
// are not handled
TEST_F(FireEventReceivedTests, OnlyAClientsPlayerFiresIt) {
	EXPECT_FALSE(Deliver(*object, Event(u"physicsReady", LWOOBJID_EMPTY), nullptr));
	GameMessages::FireEventServerSideEvent internal(Event(u"physicsReady", LWOOBJID_EMPTY));
	EXPECT_FALSE(object->HandleMsg(internal));
	EXPECT_EQ(script.heard, 0);
}

// The object's custom event triggers run on a FireEvent of the server's own, never on a client's
TEST_F(FireEventReceivedTests, AClientsEventDoesNotSetOffCustomEventTriggers) {
	auto* const triggerComponent = object->AddComponent<TriggerComponent>(-1, "0:0");
	auto* const trigger = triggerComponent->GetTrigger();
	LUTriggers::Command toggleOff{ eTriggerCommandType::TOGGLE_TRIGGER, "self", "", "0" };
	LUTriggers::Event customEvent{ eTriggerEventType::CUSTOM_EVENT, { &toggleOff } };
	trigger->enabled = true;
	trigger->events.push_back(&customEvent);

	EXPECT_TRUE(Deliver(*object, Event(u"DoorReady", OBJECT), player.get()));
	EXPECT_EQ(script.heard, 1);
	EXPECT_TRUE(trigger->enabled);

	object->OnFireEventServerSide(object.get(), "DoorReady");
	EXPECT_EQ(script.heard, 2);
	EXPECT_FALSE(trigger->enabled);
	trigger->events.clear();
}

// "ZonePlayer" is acted on only for a player the launchpad launched (live: 119 of 119 after the pad's RocketEquipped
// for that player); without a launch, or fired at an object that is no launchpad, nothing happens and the script does
// not hear it
TEST_F(FireEventReceivedTests, ZonePlayerIsOnlyForThePlayerThePadLaunched) {
	CDClientDatabase::ExecuteDML("CREATE TABLE RocketLaunchpadControlComponent (id INTEGER, targetZone INTEGER, defaultZoneID INTEGER, targetScene TEXT, gmLevel INTEGER, useLaunchPrecondition INTEGER, launchPrecondition TEXT, useAltLandingPrecondition INTEGER, altLandingPrecondition TEXT, altLandingSpawnPointName TEXT);");
	auto* const pad = object->AddComponent<RocketLaunchpadControlComponent>(-1);
	EXPECT_FALSE(Deliver(*object, Event(u"ZonePlayer", PLAYER), player.get()));
	EXPECT_EQ(script.heard, 0);

	// Launch records the zone the player goes to (the transfer itself asks the master, which tests have none of)
	EXPECT_FALSE(pad->HasLaunched(*player));
	pad->SetSelectedMapId(PLAYER, 1100);
	EXPECT_TRUE(pad->HasLaunched(*player));
	EXPECT_FALSE(pad->HasLaunched(*other));
	EXPECT_FALSE(Deliver(*object, Event(u"ZonePlayer", PLAYER + 1), other.get())); // another player, not launched
	EXPECT_EQ(script.heard, 0);
}

TEST_F(FireEventReceivedTests, ZonePlayerAtAnObjectThatIsNoLaunchpadDoesNothing) {
	EXPECT_FALSE(Deliver(*object, Event(u"ZonePlayer", PLAYER), player.get()));
	EXPECT_EQ(script.heard, 0);
}

// A launcher placed in a scene file without a spawner (Nimbus Station's property launcher, LOT 14290): the client
// loads it from its own copy of the scene, so the server never constructs it (network ID 0), and the ZonePlayer its
// client fires at it after the launch is acted on
TEST_F(FireEventReceivedTests, ZonePlayerAtASceneLauncherTheServerNeverSent) {
	CDClientDatabase::ExecuteDML("CREATE TABLE RocketLaunchpadControlComponent (id INTEGER, targetZone INTEGER, defaultZoneID INTEGER, targetScene TEXT, gmLevel INTEGER, useLaunchPrecondition INTEGER, launchPrecondition TEXT, useAltLandingPrecondition INTEGER, altLandingPrecondition TEXT, altLandingSpawnPointName TEXT);");
	EntityInfo sceneInfo = info;
	sceneInfo.lot = 14290;
	sceneInfo.scene = 0;
	sceneInfo.sceneObject = true;
	Entity launcher(0x0000400000386A0BLL, sceneInfo);
	launcher.Initialize();
	FireEventProbe launcherScript;
	launcher.AddComponent<ScriptComponent>(-1)->SetScript(&launcherScript);
	auto* const pad = launcher.AddComponent<RocketLaunchpadControlComponent>(-1);
	ASSERT_TRUE(launcher.IsSceneObject());
	ASSERT_EQ(launcher.GetNetworkId(), 0);
	EXPECT_TRUE(EntityManager::IsSentTo(launcher, *player));

	// not before the pad launched the player
	EXPECT_FALSE(Deliver(launcher, Event(u"ZonePlayer", PLAYER), player.get()));
	auto& master = static_cast<dServerMock*>(Game::server)->masterPackets;
	master.clear();
	pad->SetSelectedMapId(PLAYER, 1150);
	EXPECT_TRUE(Deliver(launcher, Event(u"ZonePlayer", PLAYER), player.get()));
	EXPECT_EQ(launcherScript.heard, 1);
	EXPECT_EQ(master.size(), 1u); // the transfer asked of the master
	EXPECT_FALSE(Deliver(launcher, Event(u"ZonePlayer", PLAYER + 1), other.get())); // another player, not launched
	EXPECT_EQ(launcherScript.heard, 1);
	EXPECT_EQ(master.size(), 1u);

	// An object made at run time with no spawner is not a scene object: never constructed, its events are refused
	Entity runtime(0x0000400000386A0CLL, info);
	runtime.Initialize();
	EXPECT_FALSE(runtime.IsSceneObject());
	EXPECT_FALSE(EntityManager::IsSentTo(runtime, *player));
}

// A launcher added at run time with a spawner (a vanity launcher cloned from a property launcher) is constructed and
// ghosted: its ZonePlayer is acted on while the player's client has it
TEST_F(FireEventReceivedTests, ZonePlayerAtAConstructedLauncherOnlyWhileTheClientHasIt) {
	CDClientDatabase::ExecuteDML("CREATE TABLE RocketLaunchpadControlComponent (id INTEGER, targetZone INTEGER, defaultZoneID INTEGER, targetScene TEXT, gmLevel INTEGER, useLaunchPrecondition INTEGER, launchPrecondition TEXT, useAltLandingPrecondition INTEGER, altLandingPrecondition TEXT, altLandingSpawnPointName TEXT);");
	EntityInfo spawnedInfo = info;
	spawnedInfo.lot = 14216;
	spawnedInfo.spawnerID = 0x0000400000000001LL;
	Entity launcher(0x0400400000000050LL, spawnedInfo);
	launcher.Initialize();
	FireEventProbe launcherScript;
	launcher.AddComponent<ScriptComponent>(-1)->SetScript(&launcherScript);
	auto* const pad = launcher.AddComponent<RocketLaunchpadControlComponent>(-1);
	EXPECT_FALSE(launcher.IsSceneObject());
	pad->SetSelectedMapId(PLAYER, 1150);
	EXPECT_FALSE(Deliver(launcher, Event(u"ZonePlayer", PLAYER), player.get())); // never constructed

	launcher.SetNetworkId(50);
	launcher.SetIsGhostingCandidate(true);
	auto* const ghost = player->AddComponent<GhostComponent>(-1);
	EXPECT_FALSE(Deliver(launcher, Event(u"ZonePlayer", PLAYER), player.get())); // not in the player's scope
	auto& master = static_cast<dServerMock*>(Game::server)->masterPackets;
	master.clear();
	ghost->ObserveEntity(launcher.GetObjectID());
	EXPECT_TRUE(Deliver(launcher, Event(u"ZonePlayer", PLAYER), player.get()));
	EXPECT_EQ(launcherScript.heard, 1);
	EXPECT_EQ(master.size(), 1u);
}

// A client fires events only at what it has: never at another player, never at an object the server did not send it
TEST_F(FireEventReceivedTests, OnlyObjectsTheClientHasHearIt) {
	// another player (its own player may be addressed)
	EXPECT_FALSE(Deliver(*other, Event(u"start", PLAYER), player.get()));
	info.lot = 1;
	Entity self(PLAYER + 5, info);
	self.Initialize();
	self.AddComponent<ScriptComponent>(-1)->SetScript(&script);
	EXPECT_TRUE(Deliver(self, Event(u"start", self.GetObjectID()), &self));
	EXPECT_EQ(script.heard, 1);

	// an object never constructed for anyone
	info.lot = 999;
	Entity hidden(OBJECT + 1, info);
	hidden.Initialize();
	FireEventProbe hiddenScript;
	hidden.AddComponent<ScriptComponent>(-1)->SetScript(&hiddenScript);
	EXPECT_FALSE(Deliver(hidden, Event(u"physicsReady", LWOOBJID_EMPTY), player.get()));

	// a ghosted object only while the player's client has it
	hidden.SetNetworkId(41);
	hidden.SetIsGhostingCandidate(true);
	auto* const ghost = player->AddComponent<GhostComponent>(-1);
	EXPECT_FALSE(Deliver(hidden, Event(u"physicsReady", LWOOBJID_EMPTY), player.get()));
	ghost->ObserveEntity(hidden.GetObjectID());
	EXPECT_TRUE(Deliver(hidden, Event(u"physicsReady", LWOOBJID_EMPTY), player.get()));
	ghost->GhostEntity(hidden.GetObjectID());
	EXPECT_FALSE(Deliver(hidden, Event(u"physicsReady", LWOOBJID_EMPTY), player.get()));
	EXPECT_EQ(hiddenScript.heard, 1);
}

// The sender a client's script names is nobody, the object, another object or its own player; never another player
TEST_F(FireEventReceivedTests, TheSenderIsNeverAnotherPlayer) {
	EXPECT_FALSE(Deliver(*object, Event(u"achieve", PLAYER + 1), player.get()));
	EXPECT_EQ(script.heard, 0);
	EXPECT_TRUE(Deliver(*object, Event(u"achieve", PLAYER), player.get()));
	EXPECT_TRUE(Deliver(*object, Event(u"setupActivity", OBJECT), player.get()));
	EXPECT_TRUE(Deliver(*object, Event(u"physicsReady", LWOOBJID_EMPTY), player.get()));
	EXPECT_TRUE(Deliver(*object, Event(u"attemptCollection", 0x0000400000000777LL), player.get())); // not loaded: nullptr
	EXPECT_EQ(script.heard, 4);
	EXPECT_EQ(script.lastSender, nullptr);
}

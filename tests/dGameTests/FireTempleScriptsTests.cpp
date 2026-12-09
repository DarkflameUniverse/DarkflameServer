#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "Entity.h"
#include "GameMessages.h"
#include "02_server/Map/General/KillCounterUtil.h"
#include "02_server/Map/General/SpinnersVol.h"
#include "02_server/Map/General/DoorIndicatorServer.h"
#include "02_server/Map/General/ElementalChestsServer.h"
#include "CDClientDatabase.h"
#include "02_server/Map/General/ZoneFireTempleServer.h"
#include "EffectsMessages.h"
#include "02_server/Map/General/EventCounterUtil.h"
#include "02_server/Map/General/BossGarmadonTornado.h"
#include "02_server/Map/General/WavesManagerServer.h"
#include "02_server/Map/General/BossManagerServer.h"
#include "02_server/Map/General/Ninjago/FireTempleBossActivatorsServer.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "EntityManager.h"
#include "BitStream.h"
#include "02_server/Map/General/Ninjago/NjIceRailActivator.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CombatMessages.h"
#include "DestroyableComponent.h"
#include "MovementMessages.h"
#include "ObjectMessages.h"
#include "RailActivatorComponent.h"
#include "eKillType.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"

namespace {
	// Delivers a timer to the object, as the server does
	void FireTimer(Entity& entity, const std::string& name) {
		GameMessages::TimerDone timer;
		timer.name = name;
		entity.HandleMsg(timer);
	}

	// A kill counter extension that records its limit events
	class TestCounter : public KillCounterUtil {
	public:
		std::vector<bool> events;
	protected:
		void ProcessEvent(Entity* self, bool upperLimitReached) override { events.push_back(upperLimitReached); }
	};
}

class FireTempleScriptsTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

// L_KILL_COUNTER_UTIL: events named by the object's config count up to max and back down to min; past either end
// nothing more happens
TEST_F(FireTempleScriptsTest, KillCounterCountsToItsLimits) {
	info.settings.Insert<int32_t>(u"max", 2);
	info.settings.Insert<std::u16string>(u"up", u"increment");
	info.settings.Insert<std::u16string>(u"down", u"decrement");
	Entity entity(288300744895900200, info);
	info.settings.values.clear();
	TestCounter counter;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&counter);
	counter.OnStartup(&entity);
	EXPECT_EQ(entity.GetVar<int32_t>(u"min"), 0);
	EXPECT_EQ(entity.GetVar<int32_t>(u"max"), 2);

	entity.OnFireEventServerSide(&entity, "up", 0, 0, 0);
	EXPECT_TRUE(counter.events.empty());
	entity.OnFireEventServerSide(&entity, "up", 0, 0, 0);
	ASSERT_EQ(counter.events.size(), 1u);
	EXPECT_TRUE(counter.events[0]);
	EXPECT_EQ(entity.GetVar<int32_t>(u"counter"), 2);
	entity.OnFireEventServerSide(&entity, "up", 0, 0, 0);
	EXPECT_EQ(entity.GetVar<int32_t>(u"counter"), 2);
	// An event the config does not name does nothing
	entity.OnFireEventServerSide(&entity, "increment", 0, 0, 0);
	EXPECT_EQ(entity.GetVar<int32_t>(u"counter"), 2);

	entity.OnFireEventServerSide(&entity, "down", 0, 0, 0);
	entity.OnFireEventServerSide(&entity, "down", 0, 0, 0);
	ASSERT_EQ(counter.events.size(), 2u);
	EXPECT_FALSE(counter.events[1]);
	EXPECT_EQ(entity.GetVar<int32_t>(u"counter"), 0);
	entity.OnFireEventServerSide(&entity, "down", 0, 0, 0);
	EXPECT_EQ(entity.GetVar<int32_t>(u"counter"), 0);
}

// Without max or spawn networks the counter's max is 1
TEST_F(FireTempleScriptsTest, KillCounterWithoutNetworksCountsToOne) {
	Entity entity(288300744895900201, info);
	TestCounter counter;
	counter.OnStartup(&entity);
	EXPECT_EQ(entity.GetVar<int32_t>(u"max"), 1);
}

// The spinner volumes at max: a timer, then the rail's network; at min nothing
TEST_F(FireTempleScriptsTest, SpinnersVolStartsItsRailTimerAtMax) {
	info.settings.Insert<int32_t>(u"max", 1);
	info.settings.Insert<std::u16string>(u"up", u"increment");
	Entity entity(288300744895900202, info);
	info.settings.values.clear();
	BSpinnersVol blades;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&blades);
	blades.OnStartup(&entity);
	EXPECT_FALSE(entity.HasTimer("SpawnIceRail"));
	entity.OnFireEventServerSide(&entity, "up", 0, 0, 0);
	// (a new timer starts on the object's next update)
	entity.Update(0.0f);
	EXPECT_TRUE(entity.HasTimer("SpawnIceRail"));
	// No spawner of that name: nothing to activate
	FireTimer(entity, "SpawnIceRail");
}

// L_DOOR_INDICATOR_SERVER: either named event lights the flame; any other does nothing
TEST_F(FireTempleScriptsTest, DoorIndicatorLightsOnEitherEvent) {
	info.settings.Insert<std::u16string>(u"name_activated_event", u"DoorOpen");
	info.settings.Insert<std::u16string>(u"name_deactivated_event", u"DoorClose");
	Entity entity(288300744895900203, info);
	info.settings.values.clear();
	DoorIndicatorServer indicator;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&indicator);
	entity.OnFireEventServerSide(&entity, "Other", 0, 0, 0);
	EXPECT_FALSE(entity.GetNetworkVar<bool>(u"FlameOn"));
	entity.OnFireEventServerSide(&entity, "DoorClose", 0, 0, 0);
	EXPECT_TRUE(entity.GetNetworkVar<bool>(u"FlameOn"));
}

// L_ELEMENTAL_CHESTS_SERVER: the flag set on use is the chest's precondition's target
TEST_F(FireTempleScriptsTest, ElementalChestFlagIsItsPreconditionsTarget) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE Preconditions (id INTEGER, type INTEGER, targetLOT TEXT, targetCount INTEGER, validContexts INTEGER);");
	CDClientDatabase::ExecuteDML("INSERT INTO Preconditions VALUES (321, 23, '2063', 1, 0);");
	EXPECT_EQ(ElementalChestsServer::PreconditionFlag("321"), 2063u);
	EXPECT_EQ(ElementalChestsServer::PreconditionFlag("322"), std::nullopt);
	EXPECT_EQ(ElementalChestsServer::PreconditionFlag(""), std::nullopt);
}

// L_ZONE_FIRE_TEMPLE_SERVER: the close button asks once to confirm; no keeps the player here, and the box can be asked
// for again
TEST_F(FireTempleScriptsTest, FireTempleExitAsksToConfirm) {
	Entity zone(288300744895900204, info);
	Entity player(288300744895900205, info);
	ZoneFireTempleServer script;
	zone.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);
	// The answers as the zone control's script component passes them on (the player that answered as sender)
	const auto answer = [&zone, &player](const int32_t button, const std::u16string& identifier) {
		GameMessages::MessageBoxRespondEvent event;
		event.sender = &player;
		event.msg.iButton = button;
		event.msg.identifier = identifier;
		ScriptComponent::Forward(zone, event);
	};
	auto* const mock = static_cast<dServerMock*>(Game::server);
	mock->ClearSentPackets();
	answer(1, u"ActivityButton");
	EXPECT_EQ(mock->GetSentPackets().size(), 1u);
	// Asked again before answering: nothing more
	answer(1, u"ActivityButton");
	EXPECT_EQ(mock->GetSentPackets().size(), 1u);
	answer(0, u"Exit");
	answer(1, u"ActivityButton");
	EXPECT_EQ(mock->GetSentPackets().size(), 2u);
}

// L_ZONE_FIRE_TEMPLE_SERVER keeps ZoneLoadedInfo's player count (the match the instance was started for) as
// initialPlayerCount; the waves manager plays a large team's waves above 2
TEST_F(FireTempleScriptsTest, LaunchSizePicksLargeTeam) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto* const zone = Game::entityManager->CreateEntity(info, nullptr, nullptr, true, 0x3FFF'FFFFFFFELL);
	ASSERT_EQ(Game::entityManager->GetZoneControlEntity(), zone);
	ZoneFireTempleServer zoneScript;
	zone->AddComponent<ScriptComponent>(-1, "", false)->SetScript(&zoneScript);
	WavesManagerServer waves;
	for (const auto [players, large] : { std::pair{ 0, false }, std::pair{ 2, false }, std::pair{ 3, true }, std::pair{ 4, true } }) {
		GameMessages::ZoneLoadedInfo loaded;
		loaded.maxPlayersSoft = players;
		zone->OnZoneLoadedInfo(loaded);
		EXPECT_EQ(zone->GetVar<int32_t>(u"initialPlayerCount"), players);

		Entity manager(288300744895900220 + players, info);
		manager.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&waves);
		GameMessages::CollisionPhantom phantom;
		phantom.other = &manager;
		manager.HandleMsg(phantom);
		EXPECT_EQ(manager.GetVar<bool>(u"LargeTeam"), large) << players;
	}
}

// L_EVENT_COUNTER_UTIL: max 1 by default; reaching it fires the max event at its group, once
TEST_F(FireTempleScriptsTest, EventCounterFiresAtMax) {
	info.settings.Insert<std::u16string>(u"hit", u"increment");
	info.settings.Insert<std::u16string>(u"maxHit_event", u"Open");
	info.settings.Insert<std::u16string>(u"maxHit_group", u"TestDoors");
	Entity entity(288300744895900206, info);
	info.settings.values.clear();
	EventCounterUtil counter;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&counter);
	counter.OnStartup(&entity);
	EXPECT_EQ(entity.GetVar<int32_t>(u"max"), 1);
	entity.OnFireEventServerSide(&entity, "hit", 0, 0, 0);
	EXPECT_EQ(entity.GetVar<int32_t>(u"counter"), 1);
	entity.OnFireEventServerSide(&entity, "hit", 0, 0, 0);
	EXPECT_EQ(entity.GetVar<int32_t>(u"counter"), 1);
}

// L_BOSS_GARMADON_TORNADO: the bomb wait is a whole number of seconds from half the element's delay to all of it, and
// the boss manager's NewElement picks the element by its place in the order
TEST_F(FireTempleScriptsTest, TornadoBombsSoonerForLaterElements) {
	for (int32_t i = 0; i < 50; i++) {
		const auto earth = BossGarmadonTornado::BombDelay("earth");
		EXPECT_GE(earth, 20);
		EXPECT_LE(earth, 40);
		const auto fire = BossGarmadonTornado::BombDelay("fire");
		EXPECT_GE(fire, 14);
		EXPECT_LE(fire, 28);
	}
	Entity entity(288300744895900207, info);
	BossGarmadonTornado tornado;
	entity.AddComponent<ScriptComponent>(-1, "", false)->SetScript(&tornado);
	entity.NotifyObject(&entity, "NewElement", 3);
	EXPECT_EQ(entity.GetVar<std::string>(u"CurrentElement"), "lightning");
	entity.NotifyObject(&entity, "NewElement", 0);
	EXPECT_EQ(entity.GetVar<std::string>(u"CurrentElement"), "lightning");
}

// L_WAVES_MANAGER_SERVER: it hears its spinners being sent SpawnedEnemiesDead (a FireEvent subscription), stops
// listening to each, and when the last is done waits a moment and shows the door
TEST_F(FireTempleScriptsTest, WavesManagerHearsItsSpinnersFinish) {
	// Creating an entity looks its LOT up in the CDClient
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto* const manager = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900210);
	auto* const first = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900211);
	auto* const second = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900212);
	WavesManagerServer waves;
	manager->SetVar<int32_t>(u"SpinnersActive", 2);
	first->Subscribe(manager->GetObjectID(), &waves, "FireEvent");
	second->Subscribe(manager->GetObjectID(), &waves, "FireEvent");

	first->OnFireEventServerSide(first, "SomethingElse");
	EXPECT_EQ(manager->GetVar<int32_t>(u"SpinnersActive"), 2);
	first->OnFireEventServerSide(first, "SpawnedEnemiesDead");
	EXPECT_EQ(manager->GetVar<int32_t>(u"SpinnersActive"), 1);
	// No longer listening to the first
	first->OnFireEventServerSide(first, "SpawnedEnemiesDead");
	EXPECT_EQ(manager->GetVar<int32_t>(u"SpinnersActive"), 1);
	manager->Update(0.0f);
	EXPECT_FALSE(manager->HasTimer("ShowDoor"));

	second->OnFireEventServerSide(second, "SpawnedEnemiesDead");
	EXPECT_EQ(manager->GetVar<int32_t>(u"SpinnersActive"), 0);
	manager->Update(0.0f);
	EXPECT_TRUE(manager->HasTimer("ShowDoor"));
}

// The waves as the Lua has them: three, the last with eight kinds
TEST_F(FireTempleScriptsTest, WavesManagerWaves) {
	ASSERT_EQ(WavesManagerServer::Waves().size(), 3u);
	EXPECT_EQ(WavesManagerServer::Waves()[2].size(), 8u);
	EXPECT_EQ(WavesManagerServer::Waves()[0][0].largeNum, 3);
}

namespace {
	class CelebrationListener : public CppScripts::Script {
	public:
		std::vector<LWOOBJID> heard;
		void NotifyCelebrationCompleted(Entity* self, Entity* player) override { heard.push_back(player->GetObjectID()); }
	};
}

// The client's CelebrationCompleted (no payload) reaches the scripts that subscribed to the player, until they cancel
TEST_F(FireTempleScriptsTest, CelebrationCompletedReachesSubscribers) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto* const manager = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900220);
	auto* const player = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900221);
	Character character(1, nullptr);
	player->AddComponent<CharacterComponent>(-1, &character, GameMessageTestUtils::ClientAddress());
	CelebrationListener listener;
	player->Subscribe(manager->GetObjectID(), &listener, "CelebrationCompleted");
	GameMessages::CelebrationCompleted message;
	RakNet::BitStream bitStream;
	message.Serialize(bitStream);
	EXPECT_EQ(bitStream.GetNumberOfBitsUsed(), 0u);
	// As the player's client sends it
	const auto receive = [&] {
		message.target = player->GetObjectID();
		GameMessages::CelebrationCompletedEvent event(message);
		event.sysAddr = GameMessageTestUtils::ClientAddress();
		event.sender = player;
		player->HandleMsg(event);
	};
	receive();
	ASSERT_EQ(listener.heard.size(), 1u);
	EXPECT_EQ(listener.heard[0], player->GetObjectID());
	player->Unsubscribe(manager->GetObjectID(), "CelebrationCompleted");
	receive();
	EXPECT_EQ(listener.heard.size(), 1u);
}

namespace {
	class RailListener : public CppScripts::Script {
	public:
		std::vector<int32_t> waypoints;
		void NotifyPlayerRailArrived(Entity* self, Entity* activator, const std::u16string& pathName, int32_t waypointNumber) override {
			waypoints.push_back(waypointNumber);
		}
	};
}

// A rail activator's subscribers hear its riders reach the waypoints of its rail
TEST_F(FireTempleScriptsTest, RailArrivalReachesTheActivatorsSubscribers) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto* const manager = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900230);
	auto* const activator = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900231);
	RailListener listener;
	activator->Subscribe(manager->GetObjectID(), &listener, "PlayerRailArrivedNotification");
	activator->NotifyPlayerRailArrived(u"BossRail", 5);
	ASSERT_EQ(listener.waypoints.size(), 1u);
	EXPECT_EQ(listener.waypoints[0], 5);
	activator->Unsubscribe(manager->GetObjectID(), "PlayerRailArrivedNotification");
	activator->NotifyPlayerRailArrived(u"BossRail", 6);
	EXPECT_EQ(listener.waypoints.size(), 1u);
}

// L_BOSS_MANAGER_SERVER: a wave starts each time Garmadon loses another fifth of his health
TEST_F(FireTempleScriptsTest, BossWavesAtEachFifthOfGarmadonsHealth) {
	EXPECT_FALSE(BossManagerServer::ReachedWave(81.0f, 100.0f, 1));
	EXPECT_TRUE(BossManagerServer::ReachedWave(80.0f, 100.0f, 1));
	EXPECT_FALSE(BossManagerServer::ReachedWave(61.0f, 100.0f, 2));
	EXPECT_TRUE(BossManagerServer::ReachedWave(20.0f, 100.0f, 4));
}

// The intro celebration's end (the last player's) starts the start camera timers; the manager knows it was the intro
TEST_F(FireTempleScriptsTest, BossManagerBranchesOnTheCelebrationItStarted) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto* const manager = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900240);
	auto* const player = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900241);
	BossManagerServer boss;
	manager->SetVar<int32_t>(u"CurrentCelebration", 26);
	manager->SetVar<int32_t>(u"PlayersInCutscene", 1);
	player->Subscribe(manager->GetObjectID(), &boss, "CelebrationCompleted");
	player->NotifyCelebrationCompleted();
	manager->Update(0.0f);
	EXPECT_TRUE(manager->HasTimer("KillStartingPortal"));
	EXPECT_TRUE(manager->HasTimer("UnstunTornado"));
	// No longer subscribed
	player->NotifyCelebrationCompleted();
	EXPECT_EQ(manager->GetVar<int32_t>(u"PlayersInCutscene"), 0);
}

namespace {
	class ActivatorListener : public CppScripts::Script {
	public:
		std::vector<int32_t> nodes;
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&ActivatorListener::OnNotifyObject>();
		}
		void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
			if (GeneralUtils::UTF16ToWTF8(event.msg.name) == "ActivatorUsed") nodes.push_back(event.msg.param1);
		}
	};
}

// L_FIRETEMPLE_BOSS_ACTIVATORS_SERVER: used (no quick build to wait for), it tells the boss manager its spawner node
TEST_F(FireTempleScriptsTest, BossActivatorTellsTheManagerItsNode) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto* const manager = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900250);
	ActivatorListener listener;
	manager->AddComponent<ScriptComponent>(-1, "", false)->SetScript(&listener);
	manager->AddToGroup("BossManager");
	auto activatorInfo = info;
	activatorInfo.settings.Insert<int32_t>(u"spawner_node_id", 3);
	auto* const activator = Game::entityManager->CreateEntity(activatorInfo, nullptr, nullptr, false, 288300744895900251);
	auto* const player = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900252);
	FireTempleBossActivatorsServer script;
	activator->AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);
	// The use as Entity::RequestUse passes it to the script
	GameMessages::RequestUse use;
	use.object = activator->GetObjectID();
	GameMessages::RequestUseEvent event(use, *player);
	ScriptComponent::Forward(*activator, event);
	ASSERT_EQ(listener.nodes.size(), 1u);
	EXPECT_EQ(listener.nodes[0], 3);
}

namespace {
	// The game messages with this ID among captured packets, read into T
	template<typename T>
	std::vector<T> SentGameMessages(const std::vector<CapturedPacket>& packets, const MessageType::Game id) {
		std::vector<T> found;
		for (const auto& packet : packets) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			bitStream.IgnoreBytes(8); // CLIENT GAME_MSG header
			LWOOBJID target{};
			MessageType::Game messageID{};
			if (!bitStream.Read(target) || !bitStream.Read(messageID) || messageID != id) continue;
			T msg;
			if (!msg.Deserialize(bitStream)) continue;
			msg.target = target;
			found.push_back(msg);
		}
		return found;
	}
}

// L_ICE_RAIL_ACTIVATOR_SERVER end to end: the rider uses the ice rail, its client tells the activator (the message's
// object) of each waypoint; at the break point the block of BlockGroup (level groups end in ';') plays explode at
// once and, when the animation is done (half a second without one), dies violently
TEST_F(FireTempleScriptsTest, IceRailBreaksItsBlockAtTheBreakPoint) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");

	auto activatorInfo = info;
	activatorInfo.settings.Insert<int32_t>(u"BreakPoint", 4);
	activatorInfo.settings.Insert<std::u16string>(u"BlockGroup", u"4StatuesIceBlock01");
	activatorInfo.settings.Insert<std::u16string>(u"rail_path", u"4Statues_I_Rail1");
	activatorInfo.settings.Insert<bool>(u"rail_notify_activator_arrived", true);
	auto* const activator = Game::entityManager->CreateEntity(activatorInfo, nullptr, nullptr, false, 288300744895900260);
	NjIceRailActivator script;
	activator->AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);
	auto* const rail = activator->AddComponent<RailActivatorComponent>(-1);

	auto blockInfo = info;
	blockInfo.lot = 13186;
	blockInfo.settings.Insert<std::u16string>(u"groupID", u"4StatuesIceBlock01;");
	auto* const block = Game::entityManager->CreateEntity(blockInfo, nullptr, nullptr, false, 288300744895900261);
	auto* const blockDestroyable = block->AddComponent<DestroyableComponent>(-1);
	blockDestroyable->SetMaxHealth(1.0f);
	blockDestroyable->SetHealth(1);
	const auto blockID = block->GetObjectID();

	auto* const rider = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900262);
	auto character = std::make_unique<Character>(1, nullptr);
	rider->SetCharacter(character.get());
	rider->AddComponent<CharacterComponent>(-1, character.get(), GameMessageTestUtils::ClientAddress());

	GameMessages::RequestUse use;
	GameMessages::RequestUseEvent event(use, *rider);
	rail->OnRequestUse(event);
	ASSERT_EQ(rail->GetEntitiesOnRail(), std::vector<LWOOBJID>{ rider->GetObjectID() });

	GameMessages::PlayerRailArrivedNotification arrived;
	arrived.target = activator->GetObjectID();
	arrived.pathName = u"4Statues_I_Rail1";
	// the arrival as the client of a player sends it to the activator
	const auto deliver = [&](Entity* const sender, const SystemAddress& address) {
		GameMessages::NetGameMsgEvent<GameMessages::PlayerRailArrivedNotification> received(arrived);
		received.sysAddr = address;
		received.sender = sender;
		return activator->HandleMsg(received);
	};

	// Before the break point nothing happens
	arrived.waypointNumber = 3;
	auto sent = PacketTestUtils::Capture([&] { deliver(rider, GameMessageTestUtils::ClientAddress()); });
	EXPECT_TRUE(SentGameMessages<GameMessages::PlayAnimation>(sent, MessageType::Game::PLAY_ANIMATION).empty());

	// From a client that is not riding this rail, nothing happens
	arrived.waypointNumber = 4;
	sent = PacketTestUtils::Capture([&] { EXPECT_FALSE(deliver(nullptr, GameMessageTestUtils::ClientAddress())); });
	EXPECT_TRUE(SentGameMessages<GameMessages::PlayAnimation>(sent, MessageType::Game::PLAY_ANIMATION).empty());

	// At the break point the block plays explode at once
	sent = PacketTestUtils::Capture([&] { deliver(rider, GameMessageTestUtils::ClientAddress()); });
	const auto animations = SentGameMessages<GameMessages::PlayAnimation>(sent, MessageType::Game::PLAY_ANIMATION);
	ASSERT_EQ(animations.size(), 1u);
	EXPECT_EQ(animations[0].target, blockID);
	EXPECT_EQ(animations[0].animationID, u"explode");
	EXPECT_TRUE(animations[0].bPlayImmediate);
	EXPECT_FALSE(blockDestroyable->GetIsDead());

	// Not before the animation is done (a new timer starts on the next tick)
	sent = PacketTestUtils::Capture([&] { activator->Update(0.0f); activator->Update(0.4f); });
	EXPECT_TRUE(SentGameMessages<GameMessages::Die>(sent, MessageType::Game::DIE).empty());

	// Then it dies violently, with no killer (RequestDie names none)
	sent = PacketTestUtils::Capture([&] { activator->Update(0.2f); });
	const auto deaths = SentGameMessages<GameMessages::Die>(sent, MessageType::Game::DIE);
	ASSERT_EQ(deaths.size(), 1u);
	EXPECT_EQ(deaths[0].target, blockID);
	EXPECT_EQ(deaths[0].killType, eKillType::VIOLENT);
	EXPECT_EQ(deaths[0].killerID, LWOOBJID_EMPTY);

	rider->SetCharacter(nullptr);
}

// A rail activator's subscribers hear a rider's arrival sent to that activator, and only from its riders
TEST_F(FireTempleScriptsTest, RailArrivalFromTheRiderReachesSubscribers) {
	CDClientDatabase::Connect(":memory:");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
	CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
	auto* const manager = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900263);
	auto* const activator = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900264);
	auto* const rail = activator->AddComponent<RailActivatorComponent>(-1);
	RailListener listener;
	activator->Subscribe(manager->GetObjectID(), &listener, "PlayerRailArrivedNotification");

	auto* const rider = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900265);
	auto character = std::make_unique<Character>(1, nullptr);
	rider->SetCharacter(character.get());
	rider->AddComponent<CharacterComponent>(-1, character.get(), GameMessageTestUtils::ClientAddress());

	GameMessages::PlayerRailArrivedNotification arrived;
	arrived.pathName = u"BossRail";
	arrived.waypointNumber = 5;
	const auto deliver = [&](Entity* const sender) {
		GameMessages::NetGameMsgEvent<GameMessages::PlayerRailArrivedNotification> received(arrived);
		received.sysAddr = GameMessageTestUtils::ClientAddress();
		received.sender = sender;
		return activator->HandleMsg(received);
	};
	// Not riding yet
	EXPECT_FALSE(deliver(rider));
	EXPECT_TRUE(listener.waypoints.empty());

	GameMessages::RequestUse use;
	GameMessages::RequestUseEvent event(use, *rider);
	rail->OnRequestUse(event);
	// another player's client, a client without a player, the server's own send: not the rider
	auto* const stranger = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, 288300744895900266);
	EXPECT_FALSE(deliver(stranger));
	EXPECT_FALSE(deliver(nullptr));
	GameMessages::NetGameMsgEvent<GameMessages::PlayerRailArrivedNotification> internal(arrived);
	EXPECT_FALSE(activator->HandleMsg(internal));
	EXPECT_TRUE(listener.waypoints.empty());
	EXPECT_TRUE(deliver(rider));
	ASSERT_EQ(listener.waypoints.size(), 1u);
	EXPECT_EQ(listener.waypoints[0], 5);

	activator->Unsubscribe(manager->GetObjectID(), "PlayerRailArrivedNotification");
	rider->SetCharacter(nullptr);
}

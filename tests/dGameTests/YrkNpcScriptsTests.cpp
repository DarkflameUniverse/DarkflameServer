// Portabello's citizens (L_YRK_NPC_ON_TIMER.lua) and its construction dirt drop (L_NP_DIRTDROP_OBJECT.lua)

#include "GameDependencies.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"

#include "ControllablePhysicsComponent.h"
#include "CppScripts.h"
#include "DestroyableComponent.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "MovementAIComponent.h"
#include "ObjectMessages.h"
#include "ProximityMonitorComponent.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "Zone.h"
#include "ZoneFile.h"
#include "dZoneManager.h"
#include "ai/YRK/NpDirtDropObject.h"
#include "ai/YRK/YrkNpcOnTimer.h"

#include <gtest/gtest.h>
#include <algorithm>

class YrkNpcScriptsTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"Factions (faction INTEGER, enemyList TEXT)",
			"WorldConfig (pegravityvalue REAL)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
	}
	void TearDown() override { TearDownDependencies(); }

	Entity* Make(const LOT lot, const char* script, const bool withMovement) {
		auto objectInfo = info;
		objectInfo.lot = lot;
		auto* const entity = Game::entityManager->CreateEntity(objectInfo, nullptr, nullptr, false, nextID++);
		entity->AddComponent<ControllablePhysicsComponent>(-1);
		entity->AddComponent<DestroyableComponent>(-1);
		if (withMovement) entity->AddComponent<MovementAIComponent>(0, MovementAIInfo{});
		entity->AddComponent<ScriptComponent>(-1, "", false)->SetScript(CppScripts::GetScript(entity, script));
		return entity;
	}

	Entity* MakeWithFaction(const int32_t faction) {
		auto* const entity = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, nextID++);
		entity->AddComponent<DestroyableComponent>(-1)->SetFaction(faction);
		return entity;
	}

	// The bytes the message would be sent as
	template <typename Message>
	static std::vector<uint8_t> Bytes(Message message) {
		auto* const mock = static_cast<dServerMock*>(Game::server);
		mock->ClearSentPackets();
		message.Send(UNASSIGNED_SYSTEM_ADDRESS);
		auto bytes = mock->GetSentPackets().back().bytes;
		mock->ClearSentPackets();
		return bytes;
	}

	static bool WasSent(const std::vector<CapturedPacket>& sent, const std::vector<uint8_t>& bytes) {
		return std::ranges::any_of(sent, [&](const CapturedPacket& packet) { return packet.bytes == bytes; });
	}

	static void Notify(Entity* self, const std::u16string& name) {
		GameMessages::NotifyObject notify;
		notify.target = self->GetObjectID();
		notify.name = name;
		GameMessages::NotifyObjectEvent event(notify);
		event.sender = self;
		static_cast<YrkNpcOnTimer*>(self->GetScript())->OnNotifyObject(self, event);
	}

	static void Enter(Entity* self, Entity* other, const std::string& name) {
		GameMessages::ProximityUpdate enter;
		enter.target = self->GetObjectID();
		enter.other = other;
		enter.name = name;
		enter.status = "ENTER";
		self->HandleMsg(enter);
	}

	LWOOBJID nextID = 0x4000000000f0001LL;
	static constexpr const char* NPC = "scripts\\ai\\YRK\\L_YRK_NPC_ON_TIMER.lua";
	static constexpr const char* DIRT_DROP = "scripts\\ai\\NP\\L_NP_DIRTDROP_OBJECT.lua";
	static constexpr LOT CITIZEN = 12373;
};

TEST_F(YrkNpcScriptsTest, ScriptsAreRegistered) {
	EXPECT_NE(dynamic_cast<YrkNpcOnTimer*>(Make(CITIZEN, NPC, true)->GetScript()), nullptr);
	EXPECT_NE(dynamic_cast<NpDirtDropObject*>(Make(3804, DIRT_DROP, false)->GetScript()), nullptr);
}

// onStartup: idle (pathing speed 0.75), the 20 wave radius, and the script runs the waypoint actions
TEST_F(YrkNpcScriptsTest, StartsIdle) {
	auto* const npc = Make(CITIZEN, NPC, true);
	npc->GetScript()->OnStartup(npc);
	EXPECT_EQ(YrkNpcOnTimer::GetState(npc), YrkNpcOnTimer::State::Idle);
	EXPECT_FLOAT_EQ(npc->GetComponent<MovementAIComponent>()->GetCurrentSpeed(), 0.75f);
	EXPECT_FALSE(npc->GetVar<bool>(u"bRunning"));
	EXPECT_EQ(npc->GetVar<int32_t>(u"WPEvent_NUM"), 1);
	const auto* const proximity = npc->GetComponent<ProximityMonitorComponent>();
	ASSERT_NE(proximity, nullptr);
	EXPECT_TRUE(proximity->GetProximitiesData().contains("WaveRadius"));
}

// A player (faction 1) coming within the wave radius gets the "emote" effect; others don't, nor does a running NPC
TEST_F(YrkNpcScriptsTest, WavesAtPlayers) {
	auto* const npc = Make(CITIZEN, NPC, true);
	npc->GetScript()->OnStartup(npc);
	const auto wave = Bytes(GameMessages::PlayFXEffect(npc->GetObjectID(), -1, u"emote", ""));
	auto* const mock = static_cast<dServerMock*>(Game::server);

	Enter(npc, MakeWithFaction(1), "WaveRadius");
	EXPECT_TRUE(WasSent(mock->GetSentPackets(), wave));
	mock->ClearSentPackets();

	Enter(npc, MakeWithFaction(4), "WaveRadius");
	Enter(npc, MakeWithFaction(1), "OtherRadius");
	EXPECT_FALSE(WasSent(mock->GetSentPackets(), wave));

	Notify(npc, u"npc_panic");
	Enter(npc, MakeWithFaction(1), "WaveRadius");
	EXPECT_FALSE(WasSent(mock->GetSentPackets(), wave));
}

// npc_panic: running at 5 until npc_idle puts it back to 0.75
TEST_F(YrkNpcScriptsTest, PanicRunsUntilIdle) {
	auto* const npc = Make(CITIZEN, NPC, true);
	npc->GetScript()->OnStartup(npc);
	auto* const movement = npc->GetComponent<MovementAIComponent>();
	Notify(npc, u"npc_panic");
	EXPECT_EQ(YrkNpcOnTimer::GetState(npc), YrkNpcOnTimer::State::Run);
	EXPECT_TRUE(npc->GetVar<bool>(u"bRunning"));
	EXPECT_FLOAT_EQ(movement->GetCurrentSpeed(), 5.0f);
	Notify(npc, u"npc_idle");
	EXPECT_EQ(YrkNpcOnTimer::GetState(npc), YrkNpcOnTimer::State::Idle);
	EXPECT_FALSE(npc->GetVar<bool>(u"bRunning"));
	EXPECT_FLOAT_EQ(movement->GetCurrentSpeed(), 0.75f);
}

// A waypoint's actions run one at a time: pathspeed at once, an emote for its animation's time (at least a second),
// and when they are all done the count starts again at 1
TEST_F(YrkNpcScriptsTest, RunsTheWaypointActions) {
	Path path{};
	path.pathName = "YrkPath";
	path.pathType = PathType::Movement;
	path.pathBehavior = PathBehavior::Loop;
	for (uint32_t i = 0; i < 2; i++) path.pathWaypoints.emplace_back().position = { 10.0f * static_cast<float>(i + 1), 0.0f, 0.0f };
	path.waypointCount = 2;
	path.pathWaypoints[0].actions.push_back({ "pathspeed", "2" });
	path.pathWaypoints[0].actions.push_back({ "emote", "wave" });
	const_cast<Zone*>(Game::zoneManager->GetZone())->AddPath(path);

	auto* const npc = Make(CITIZEN, NPC, true);
	npc->GetScript()->OnStartup(npc);
	auto* const movement = npc->GetComponent<MovementAIComponent>();
	movement->SetPath("YrkPath");

	npc->GetScript()->OnWaypointReached(npc, 0);
	EXPECT_EQ(YrkNpcOnTimer::GetState(npc), YrkNpcOnTimer::State::WayPointEvent);
	EXPECT_FLOAT_EQ(movement->GetCurrentSpeed(), 2.0f);
	EXPECT_EQ(npc->GetVar<int32_t>(u"WPEvent_NUM"), 2);

	GameMessages::TimerDone done;
	done.name = "DelayActionEmote";
	npc->HandleMsg(done);
	EXPECT_EQ(npc->GetVar<int32_t>(u"WPEvent_NUM"), 1);
	EXPECT_EQ(YrkNpcOnTimer::GetState(npc), YrkNpcOnTimer::State::WayPointEvent);

	// A waypoint without actions changes nothing
	npc->GetScript()->OnWaypointReached(npc, 1);
	EXPECT_EQ(npc->GetVar<int32_t>(u"WPEvent_NUM"), 1);
}

// "dirtDrop": the sender presses, then the drop is unusable for 5 seconds
TEST_F(YrkNpcScriptsTest, DirtDropOnceInFiveSeconds) {
	auto* const drop = Make(3804, DIRT_DROP, false);
	drop->GetScript()->OnStartup(drop);
	EXPECT_TRUE(drop->GetVar<bool>(u"Usable"));
	auto* const player = MakeWithFaction(1);
	const auto press = Bytes(GameMessages::PlayFXEffect(player->GetObjectID(), -1, u"press", ""));
	auto* const mock = static_cast<dServerMock*>(Game::server);
	mock->ClearSentPackets();

	const auto fire = [&] {
		GameMessages::FireEventServerSide msg;
		msg.target = drop->GetObjectID();
		msg.senderID = player->GetObjectID();
		msg.args = u"dirtDrop";
		GameMessages::FireEventServerSideEvent event(msg);
		event.sender = player;
		static_cast<NpDirtDropObject*>(drop->GetScript())->OnFireEventServerSide(drop, event);
	};
	fire();
	EXPECT_TRUE(WasSent(mock->GetSentPackets(), press));
	EXPECT_FALSE(drop->GetVar<bool>(u"Usable"));
	mock->ClearSentPackets();

	fire();
	EXPECT_FALSE(WasSent(mock->GetSentPackets(), press));

	GameMessages::TimerDone cooldown;
	cooldown.name = "Cooldown";
	drop->HandleMsg(cooldown);
	EXPECT_TRUE(drop->GetVar<bool>(u"Usable"));
}

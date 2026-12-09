// The Robot City intro LUP scripts on the shared Lua AI: the lawnbot (WBL_RCIntro_Robotanist.lua) and the construction
// bot (L_LUP_generic_interact.lua, also the gonk and penguin of the other LUPs).

#include "GameDependencies.h"
#include "CDClientDatabase.h"

#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "CppScripts.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "DestroyableComponent.h"
#include "MovementAIComponent.h"
#include "ControllablePhysicsComponent.h"
#include "ProximityMonitorComponent.h"
#include "zone/LUPs/RobotCity_Intro/WblRcIntroRobotanist.h"
#include "ai/WILD/LupGenericInteract.h"

#include <gtest/gtest.h>
#include <tuple>

class LupLuaAIScriptsTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"Factions (faction INTEGER, enemyList TEXT)",
			"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
			"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
	}
	void TearDown() override { TearDownDependencies(); }

	// An object of the LOT running the script registered for the path, with the movement AI a scripted object gets
	Entity* Make(const LOT lot, const char* script, const bool withMovement = true) {
		auto objectInfo = info;
		objectInfo.lot = lot;
		objectInfo.pos = SPAWN;
		auto* const entity = Game::entityManager->CreateEntity(objectInfo, nullptr, nullptr, false, nextID++);
		entity->AddComponent<ControllablePhysicsComponent>(-1)->SetPosition(SPAWN);
		entity->AddComponent<DestroyableComponent>(-1);
		if (withMovement) entity->AddComponent<MovementAIComponent>(0, MovementAIInfo{});
		entity->AddComponent<ScriptComponent>(-1, "", false)->SetScript(CppScripts::GetScript(entity, script));
		return entity;
	}

	static void ExpectWandersWithin(Entity* entity, const float radius) {
		const auto destination = entity->GetComponent<MovementAIComponent>()->GetDestination();
		// math.random(-r, r) whole units, so the edge itself can be the point
		EXPECT_LE(std::abs(destination.x - SPAWN.x), radius + 0.001f);
		EXPECT_LE(std::abs(destination.z - SPAWN.z), radius + 0.001f);
	}

	LWOOBJID nextID = 0x4000000000e0001LL;
	static constexpr NiPoint3 SPAWN{ 40.0f, 5.0f, -12.0f };
	static constexpr const char* ROBOTANIST = "scripts\\zone\\LUPs\\RobotCity Intro\\WBL_RCIntro_Robotanist.lua";
	static constexpr const char* GENERIC_INTERACT = "scripts\\ai\\WILD\\L_LUP_generic_interact.lua";
};

TEST_F(LupLuaAIScriptsTest, ScriptsAreRegistered) {
	EXPECT_NE(dynamic_cast<WblRcIntroRobotanist*>(Make(12925, ROBOTANIST)->GetScript()), nullptr);
	EXPECT_NE(dynamic_cast<LupGenericInteract*>(Make(12056, GENERIC_INTERACT)->GetScript()), nullptr);
	// The two enemies of the intro keep their combat AI only for now
	for (const auto* const script : { "scripts\\zone\\LUPs\\RobotCity Intro\\WBL_RCIntro_Seperator.lua", "scripts\\zone\\LUPs\\RobotCity Intro\\WBL_RCIntro_InfectedCitizen.lua" }) {
		EXPECT_EQ(dynamic_cast<LuaAIScript*>(Make(7672, script)->GetScript()), nullptr) << script;
	}
}

// The Set tables: a Neutral and a Passive wanderer, neither with Lua AI suspended
TEST_F(LupLuaAIScriptsTest, SetTables) {
	const auto& robotanist = WblRcIntroRobotanist::Settings();
	EXPECT_FALSE(robotanist.suspendLuaAI);
	EXPECT_FALSE(robotanist.suspendLuaMovementAI);
	EXPECT_EQ(robotanist.aggression, LuaAI::Aggression::Neutral);
	EXPECT_EQ(robotanist.movementType, LuaAI::MovementType::Wander);
	EXPECT_EQ(robotanist.wanderRadius, 8);
	EXPECT_EQ(robotanist.wanderDelayMin, 5);
	EXPECT_EQ(robotanist.wanderDelayMax, 5);
	EXPECT_FLOAT_EQ(robotanist.wanderSpeed, 0.5f);
	EXPECT_FLOAT_EQ(robotanist.tetherRadius, 80.0f);
	EXPECT_FLOAT_EQ(robotanist.tetherSpeed, 8.0f);

	const auto& interact = LupGenericInteract::Settings();
	EXPECT_FALSE(interact.suspendLuaAI);
	EXPECT_FALSE(interact.suspendLuaMovementAI);
	EXPECT_EQ(interact.aggression, LuaAI::Aggression::Passive);
	EXPECT_EQ(interact.movementType, LuaAI::MovementType::Wander);
	EXPECT_EQ(interact.wanderRadius, 10);
	EXPECT_EQ(interact.wanderDelayMin, 5);
	EXPECT_EQ(interact.wanderDelayMax, 15);
	EXPECT_FLOAT_EQ(interact.wanderSpeed, 0.5f);
	EXPECT_FLOAT_EQ(interact.tetherSpeed, 0.75f);
}

// oStart: Meander, off to a random point within the wander radius of where it spawned; on arrival a MeanderPause, and
// when that is done the next point
TEST_F(LupLuaAIScriptsTest, TheyWanderRoundWhereTheySpawned) {
	for (const auto& [lot, script, radius] : { std::tuple{ 12925, ROBOTANIST, 8.0f }, std::tuple{ 12056, GENERIC_INTERACT, 10.0f } }) {
		auto* const entity = Make(lot, script);
		entity->GetScript()->OnStartup(entity);
		auto* const machine = LuaAIScript::GetMachine(entity);
		ASSERT_NE(machine, nullptr) << script;
		EXPECT_EQ(machine->GetState(), LuaAI::State::Meander) << script;
		EXPECT_EQ(machine->GetMeanderPoint(), SPAWN) << script;
		EXPECT_FALSE(entity->GetComponent<MovementAIComponent>()->AtFinalWaypoint()) << script;
		ExpectWandersWithin(entity, radius);

		// It stays in Meander, paused, until MeanderPause is done
		machine->OnArrived();
		EXPECT_EQ(machine->GetState(), LuaAI::State::Meander) << script;
		GameMessages::TimerDone pause;
		pause.name = LuaAI::Timers::MEANDER_PAUSE;
		entity->HandleMsg(pause);
		EXPECT_EQ(machine->GetState(), LuaAI::State::Meander) << script;
		ExpectWandersWithin(entity, radius);
	}
}

// Neither is Aggressive, so oStart makes no aggroRadius proximity; the Passive one ignores hits
TEST_F(LupLuaAIScriptsTest, TheyDoNotPickFights) {
	auto* const bot = Make(12056, GENERIC_INTERACT);
	bot->GetScript()->OnStartup(bot);
	auto attackerInfo = info;
	attackerInfo.lot = 1;
	auto* const attacker = Game::entityManager->CreateEntity(attackerInfo, nullptr, nullptr, false, nextID++);
	GameMessages::OnHit hit;
	hit.attacker = attacker;
	bot->HandleMsg(hit);
	const auto* const machine = LuaAIScript::GetMachine(bot);
	EXPECT_EQ(machine->GetState(), LuaAI::State::Meander);
	EXPECT_EQ(machine->GetAttackingTarget(), LWOOBJID_EMPTY);

	auto* const robotanist = Make(12925, ROBOTANIST);
	robotanist->GetScript()->OnStartup(robotanist);
	GameMessages::ProximityUpdate enter;
	enter.other = attacker;
	enter.name = LuaAI::AGGRO_PROXIMITY;
	enter.status = "ENTER";
	robotanist->HandleMsg(enter);
	EXPECT_EQ(LuaAIScript::GetMachine(robotanist)->GetState(), LuaAI::State::Meander);
	const auto* const proximity = robotanist->GetComponent<ProximityMonitorComponent>();
	EXPECT_TRUE(!proximity || !proximity->GetProximitiesData().contains(LuaAI::AGGRO_PROXIMITY));
}

// onUse still plays "interact"
TEST_F(LupLuaAIScriptsTest, UsePlaysInteract) {
	auto* const bot = Make(12056, GENERIC_INTERACT);
	bot->GetScript()->OnStartup(bot);
	auto* const mock = static_cast<dServerMock*>(Game::server);
	mock->ClearSentPackets();
	Entity user(nextID++, info);
	GameMessages::RequestUse use;
	GameMessages::RequestUseEvent event(use, user);
	ScriptComponent::Forward(*bot, event);
	const auto sent = mock->GetSentPackets();
	mock->ClearSentPackets();
	GameMessages::PlayAnimation(bot->GetObjectID(), u"interact").Send(UNASSIGNED_SYSTEM_ADDRESS);
	const auto expected = mock->GetSentPackets().back().bytes;
	mock->ClearSentPackets();
	EXPECT_TRUE(std::ranges::any_of(sent, [&](const CapturedPacket& packet) { return packet.bytes == expected; }));
}

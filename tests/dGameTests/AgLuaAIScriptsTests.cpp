// The Avant Gardens scripts on the shared Lua AI: the Sentinel camp guards (L_AG_SENTINEL_GUARD.lua) and the quick
// build turrets (L_AG_TURRET.lua, L_AG_TURRET_FOR_SHIP.lua).

#include "GameDependencies.h"
#include "CDClientDatabase.h"

#include "Entity.h"
#include "EntityManager.h"
#include "CppScripts.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "DestroyableComponent.h"
#include "BaseCombatAIComponent.h"
#include "ControllablePhysicsComponent.h"
#include "eQuickBuildState.h"
#include "ai/AG/AgSentinelGuard.h"
#include "ai/AG/AgTurret.h"
#include "ai/AG/AgDarklingMech.h"

#include <gtest/gtest.h>

class AgLuaAIScriptsTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"Factions (faction INTEGER, enemyList TEXT)",
			"BaseCombatAIComponent (id INTEGER, aggroRadius REAL, tetherSpeed REAL, pursuitSpeed REAL, softTetherRadius REAL, hardTetherRadius REAL, minRoundLength REAL, maxRoundLength REAL, combatRoundLength REAL)",
			"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
			"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
	}
	void TearDown() override { TearDownDependencies(); }

	// An object of the LOT running the script registered for the path, with the turret's components
	Entity* Make(const LOT lot, const char* script) {
		auto objectInfo = info;
		objectInfo.lot = lot;
		objectInfo.pos = { 10.0f, 2.0f, -30.0f };
		auto* const entity = Game::entityManager->CreateEntity(objectInfo, nullptr, nullptr, false, nextID++);
		entity->AddComponent<ControllablePhysicsComponent>(-1);
		entity->AddComponent<DestroyableComponent>(-1);
		entity->AddComponent<BaseCombatAIComponent>(-1);
		entity->AddComponent<ScriptComponent>(-1, "", false)->SetScript(CppScripts::GetScript(entity, script));
		return entity;
	}

	static void StartBuild(Entity* turret, Entity* builder) {
		GameMessages::RebuildStart start;
		start.user = builder;
		turret->HandleMsg(start);
	}

	static void CancelBuild(Entity* turret) {
		GameMessages::RebuildNotifyStateEvent notify;
		notify.msg.state = eQuickBuildState::INCOMPLETE;
		turret->HandleMsg(notify);
	}

	static void Tick(Entity* turret, const int32_t times) {
		for (int32_t i = 0; i < times; i++) {
			GameMessages::TimerDone tick;
			tick.name = "TickTime";
			turret->HandleMsg(tick);
		}
	}

	LWOOBJID nextID = 0x4000000000d0001LL;
	static constexpr const char* TURRET = "scripts\\ai\\AG\\L_AG_TURRET.lua";
	static constexpr const char* SHIP_TURRET = "scripts\\ai\\AG\\L_AG_TURRET_FOR_SHIP.lua";
};

TEST_F(AgLuaAIScriptsTest, ScriptsAreRegistered) {
	EXPECT_NE(dynamic_cast<AgSentinelGuard*>(Make(6366, "scripts\\ai\\AG\\L_AG_SENTINEL_GUARD.lua")->GetScript()), nullptr);
	EXPECT_NE(dynamic_cast<AgTurret*>(Make(6254, TURRET)->GetScript()), nullptr);
	EXPECT_NE(dynamic_cast<AgTurret*>(Make(8432, SHIP_TURRET)->GetScript()), nullptr);
}

// The Set tables: both hand fights to their combat AI; only the ship's turret also drops the Lua movement
TEST_F(AgLuaAIScriptsTest, SetTables) {
	const auto& guard = AgSentinelGuard::Settings();
	EXPECT_TRUE(guard.suspendLuaAI);
	EXPECT_FALSE(guard.suspendLuaMovementAI);
	EXPECT_EQ(guard.aggroRadius, 20.0f);
	EXPECT_EQ(guard.tetherRadius, 80.0f);
	EXPECT_EQ(guard.movementType, LuaAI::MovementType::Guard);
	EXPECT_EQ(guard.aggression, LuaAI::Aggression::Aggressive);

	const auto& turret = AgTurret::Settings(false);
	const auto& ship = AgTurret::Settings(true);
	EXPECT_TRUE(turret.suspendLuaAI);
	EXPECT_FALSE(turret.suspendLuaMovementAI);
	EXPECT_TRUE(ship.suspendLuaMovementAI);
	EXPECT_EQ(turret.aggroRadius, 30.0f);
	EXPECT_EQ(turret.wanderSpeed, 0.0f);
	EXPECT_EQ(ship.wanderSpeed, 0.5f);
}

// onStartup: combat AI off until built, no gravity (AG turret only), stun and status immunities
TEST_F(AgLuaAIScriptsTest, TurretStartsDisarmed) {
	auto* const turret = Make(6254, TURRET);
	turret->GetScript()->OnStartup(turret);
	EXPECT_TRUE(turret->GetComponent<BaseCombatAIComponent>()->GetDistabled());
	EXPECT_EQ(turret->GetComponent<ControllablePhysicsComponent>()->GetGravityScale(), 0.0f);
	EXPECT_TRUE(turret->GetComponent<ControllablePhysicsComponent>()->GetImmuneToStunAttack());
	EXPECT_EQ(turret->GetVar<int32_t>(u"currentTime"), 1);
	EXPECT_EQ(turret->GetVar<int32_t>(u"building"), 0);

	auto* const ship = Make(8432, SHIP_TURRET);
	ship->GetScript()->OnStartup(ship);
	EXPECT_EQ(ship->GetComponent<ControllablePhysicsComponent>()->GetGravityScale(), 1.0f);
}

// TickTime counts seconds from 1; at the kill time it dies (currentTime back to 0) unless someone is building it
TEST_F(AgLuaAIScriptsTest, TurretDiesAtItsKillTime) {
	auto* const turret = Make(6254, TURRET);
	turret->GetScript()->OnStartup(turret);
	Tick(turret, AgTurret::KILL_TIME - 2);
	EXPECT_EQ(turret->GetVar<int32_t>(u"currentTime"), AgTurret::KILL_TIME - 1);
	Tick(turret, 1);
	EXPECT_EQ(turret->GetVar<int32_t>(u"currentTime"), 0);

	auto* const built = Make(6254, TURRET);
	built->GetScript()->OnStartup(built);
	StartBuild(built, nullptr);
	Tick(built, AgTurret::KILL_TIME);
	EXPECT_EQ(built->GetVar<int32_t>(u"currentTime"), AgTurret::KILL_TIME + 1);

	auto* const ship = Make(8432, SHIP_TURRET);
	ship->GetScript()->OnStartup(ship);
	Tick(ship, AgTurret::KILL_TIME);
	EXPECT_EQ(ship->GetVar<int32_t>(u"currentTime"), AgTurret::KILL_TIME + 1);
	Tick(ship, AgTurret::KILL_TIME_FOR_SHIP - AgTurret::KILL_TIME - 1);
	EXPECT_EQ(ship->GetVar<int32_t>(u"currentTime"), 0);
}

// Built: combat AI on, the builder owns it, the count goes on
TEST_F(AgLuaAIScriptsTest, BuiltTurretFightsForItsBuilder) {
	auto* const turret = Make(6254, TURRET);
	auto playerInfo = info;
	playerInfo.lot = 1;
	auto* const player = Game::entityManager->CreateEntity(playerInfo, nullptr, nullptr, false, nextID++);
	turret->GetScript()->OnStartup(turret);
	StartBuild(turret, player);
	EXPECT_EQ(turret->GetVar<int32_t>(u"building"), 1);
	EXPECT_EQ(turret->GetVar<LWOOBJID>(u"playerID"), player->GetObjectID());
	turret->GetScript()->OnQuickBuildComplete(turret, player);
	EXPECT_FALSE(turret->GetComponent<BaseCombatAIComponent>()->GetDistabled());
	EXPECT_EQ(turret->GetVar<int32_t>(u"building"), 0);
	EXPECT_EQ(turret->GetOwner(), player);
}

// onRebuildCancel (AG turret only): a new turret where it stands, with the original's config
TEST_F(AgLuaAIScriptsTest, CancelledBuildPutsATurretBack) {
	auto* const turret = Make(6254, TURRET);
	turret->GetScript()->OnStartup(turret);
	StartBuild(turret, nullptr);
	Tick(turret, 4);
	CancelBuild(turret);
	EXPECT_EQ(turret->GetVar<int32_t>(u"building"), 0);
	const auto turrets = Game::entityManager->GetEntitiesByLOT(AgTurret::QUICKBUILD_TURRET_LOT);
	ASSERT_EQ(turrets.size(), 2u);
	auto* const copy = turrets[0] == turret ? turrets[1] : turrets[0];
	EXPECT_EQ(copy->GetDefaultPosition(), turret->GetPosition());
	EXPECT_EQ(copy->GetVar<int32_t>(u"currentTime"), 5);
	EXPECT_EQ(copy->GetVar<int32_t>(u"rebuild_reset_time"), -1);
	EXPECT_TRUE(copy->GetVar<bool>(u"no_timed_spawn"));

	auto* const ship = Make(8432, SHIP_TURRET);
	ship->GetScript()->OnStartup(ship);
	CancelBuild(ship);
	EXPECT_TRUE(Game::entityManager->GetEntitiesByLOT(8432).size() == 1);
}

// onTemplateDie: the AI off, and a quick build turret where it fell for its killer, with the original's config
TEST_F(AgLuaAIScriptsTest, MechLeavesATurretForItsKiller) {
	auto* const mech = Make(8222, "scripts\\ai\\AG\\L_AG_DARKLING_MECH.lua");
	ASSERT_NE(dynamic_cast<AgDarklingMech*>(mech->GetScript()), nullptr);
	mech->GetScript()->OnStartup(mech);
	EXPECT_EQ(mech->GetComponent<DestroyableComponent>()->GetFactionIDs(), (std::vector<int32_t>{ AgDarklingMech::FACTION }));

	auto killerInfo = info;
	killerInfo.lot = 1;
	auto* const killer = Game::entityManager->CreateEntity(killerInfo, nullptr, nullptr, false, nextID++);
	GameMessages::DieEvent die;
	die.sender = killer;
	mech->HandleMsg(die);
	EXPECT_TRUE(LuaAIScript::GetMachine(mech)->GetAiDisabled());
	const auto turrets = Game::entityManager->GetEntitiesByLOT(AgDarklingMech::QUICKBUILD_TURRET_LOT);
	ASSERT_EQ(turrets.size(), 1u);
	EXPECT_EQ(turrets[0]->GetSpawnerID(), killer->GetObjectID());
	EXPECT_EQ(turrets[0]->GetVar<int32_t>(u"currentTime"), 0);
	EXPECT_EQ(turrets[0]->GetVar<std::u16string>(u"CheckPrecondition"), u"21");
	EXPECT_EQ(turrets[0]->GetVar<int32_t>(u"respawn"), 100000);
}

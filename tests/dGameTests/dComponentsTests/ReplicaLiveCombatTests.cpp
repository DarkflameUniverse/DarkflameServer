// Updates of an enemy's and a player's combat blocks (destroyable, base combat AI) against live serializations from the
// 2014 captures: for the same state, what the components write must be the live bits. Each live sample names its
// capture (Avant Gardens survival, CheekyMonkey) and packet.
#include "GameDependencies.h"
#include <gtest/gtest.h>
#include <memory>

#include "BaseCombatAIComponent.h"
#include "BuffComponent.h"
#include "CDClientDatabase.h"
#include "ControllablePhysicsComponent.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "RenderComponent.h"
#include "ReplicaLiveBits.h"
#include "ScriptComponent.h"
#include "SkillComponent.h"

using namespace ReplicaLiveBits;

class ReplicaLiveCombatTest : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		// The tables the combat AI and skill components read when they are made (empty: defaults)
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"BaseCombatAIComponent (id INTEGER, aggroRadius REAL, tetherSpeed REAL, pursuitSpeed REAL, softTetherRadius REAL, hardTetherRadius REAL, minRoundLength REAL, maxRoundLength REAL, combatRoundLength REAL)",
			"ObjectSkills (objectTemplate INTEGER, skillID INTEGER, castOnType INTEGER, AICombatWeight INTEGER)",
			"SkillBehavior (skillID INTEGER, behaviorID INTEGER)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
	}
	void TearDown() override { TearDownDependencies(); }

	// A Stromling (LOT 4712) as the client reads it: controllable physics, buffs, destroyable, script, skill, combat
	// AI and render, with the live object's stats (1 health, faction 4, smashable)
	struct Enemy {
		std::unique_ptr<Entity> entity;
		DestroyableComponent* destroyable{};
		BaseCombatAIComponent* ai{};
	};
	Enemy MakeStromling() {
		info.lot = 4712;
		Enemy enemy{ std::make_unique<Entity>(288300744895943166, info) };
		auto& entity = *enemy.entity;
		entity.AddComponent<ControllablePhysicsComponent>(-1);
		entity.AddComponent<BuffComponent>(-1);
		enemy.destroyable = entity.AddComponent<DestroyableComponent>(-1);
		entity.AddComponent<ScriptComponent>(-1, "", false);
		entity.AddComponent<SkillComponent>(-1);
		enemy.ai = entity.AddComponent<BaseCombatAIComponent>(-1);
		entity.AddComponent<RenderComponent>(-1);
		enemy.destroyable->SetMaxHealth(1.0f);
		enemy.destroyable->SetHealth(1);
		enemy.destroyable->AddFactionNoLookup(4);
		enemy.destroyable->SetIsSmashable(true);
		enemy.ai->SetState(AiState::idle);
		// What the construction left to send
		SerializationHex(entity, 16224);
		return enemy;
	}
};

// Live, idx 32378: the Stromling (network ID 16224) takes a player as its target. The whole packet: the AI block (state
// aggro, the target) and every other component's empty update.
TEST_F(ReplicaLiveCombatTest, EnemyTargetUpdateIsTheLivePacket) {
	auto enemy = MakeStromling();
	enemy.ai->SetState(AiState::aggro);
	enemy.ai->SetTarget(1152921508247969791);
	EXPECT_EQ(SerializationHex(*enemy.entity, 16224), "27603f0101000000ff1f07d900000010");
	// Written once: the next update has it empty
	EXPECT_EQ(Serialized(*enemy.ai), "0");
}

// Live, idx 32507: the killing blow. The destroyable block with 0 health of 1, faction 4, smashable, and no threat list
// change (the trailing 0).
TEST_F(ReplicaLiveCombatTest, EnemyDeathHealthBlockIsLive) {
	auto enemy = MakeStromling();
	enemy.destroyable->SetHealth(0);
	EXPECT_EQ(Serialized(*enemy.destroyable),
		FromHex("800000000000401f800000000000000000000000000000000000000000000803f000000000000000001000000040000008", 390));
	EXPECT_EQ(Serialized(*enemy.destroyable), "00");
}

// Live, idx 99: a player's stats after loading in (9 of 9 health, 7 of 7 armor, 28 of 28 imagination, faction 1, not
// smashable).
TEST_F(ReplicaLiveCombatTest, PlayerHealthBlockIsLive) {
	info.lot = 1;
	Entity player(1152921507004579166, info);
	auto* const destroyable = player.AddComponent<DestroyableComponent>(-1);
	destroyable->AddFactionNoLookup(1);
	destroyable->SetMaxHealth(9.0f);
	destroyable->SetHealth(9);
	destroyable->SetMaxArmor(7.0f);
	destroyable->SetArmor(7);
	destroyable->SetMaxImagination(28.0f);
	destroyable->SetImagination(28);
	EXPECT_EQ(Serialized(*destroyable),
		FromHex("848000000000082083800000000070200e00000000007020800000000000010410000e0400000e04101000000010000000", 390));
	EXPECT_EQ(Serialized(*destroyable), "00");
}

// Live, idx 32507: the whole killing-blow packet after the target update above. With the 0 health, live wrote the
// combat AI block again (state aggro, the same target) although neither had changed; in 1,056 of 1,184 live deaths it
// carried the state and target as they were.
TEST_F(ReplicaLiveCombatTest, EnemyDeathPacketIsLive) {
	auto enemy = MakeStromling();
	enemy.ai->SetState(AiState::aggro);
	enemy.ai->SetTarget(1152921508247969791);
	SerializationHex(*enemy.entity, 16224);
	enemy.destroyable->SetHealth(0);
	EXPECT_EQ(SerializationHex(*enemy.entity, 16224), "27603f0400000000000200fc00000000000000000000000000000000000000000000401f80000000000000000080000002000000501000000ff1f07d9000000100");
	EXPECT_EQ(Serialized(*enemy.ai), "0");
}

// Live, idx 72: the same player while immune (the immunity bit after the absorption points), 4 of 9 health and no
// imagination of 23.
TEST_F(ReplicaLiveCombatTest, ImmunePlayerHealthBlockIsLive) {
	info.lot = 1;
	Entity player(1152921507004579166, info);
	auto* const destroyable = player.AddComponent<DestroyableComponent>(-1);
	destroyable->AddFactionNoLookup(1);
	destroyable->SetMaxHealth(9.0f);
	destroyable->SetHealth(4);
	destroyable->SetMaxImagination(23.0f);
	destroyable->SetImagination(0);
	destroyable->SetIsImmune(true);
	EXPECT_EQ(Serialized(*destroyable),
		FromHex("820000000000082080000000000000000000000000005c2080000000400001041000000000000b84101000000010000000", 390));
}

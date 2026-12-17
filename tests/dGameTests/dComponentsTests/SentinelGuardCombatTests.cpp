// The Avant Gardens Sentinel camp guards behind the bus (LOT 6366, L_AG_SENTINEL_GUARD.lua): placed in
// nd_avant_gardens_12_sen_camp.lvl facing the battlefield, with a combat AI that neither wanders nor chases (tether and
// pursuit speed 0) and the movement AI every scripted object gets. They stand where they were placed, keep their placed
// rotation until a stromling comes into their aggro radius (19 in the level config), then turn to it and shoot.
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "BaseCombatAIComponent.h"
#include "Behavior.h"
#include "CDBehaviorParameterTable.h"
#include "CDBehaviorTemplateTable.h"
#include "CDClientDatabase.h"
#include "CDObjectSkillsTable.h"
#include "CDSkillBehaviorTable.h"
#include "ControllablePhysicsComponent.h"
#include "CppScripts.h"
#include "DestroyableComponent.h"
#include "dpWorld.h"
#include "Entity.h"
#include "EntityManager.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "MovementAIComponent.h"
#include "ReplicaLiveBits.h"
#include "ScriptComponent.h"
#include "SkillComponent.h"
#include "SkillMessages.h"
#include "ai/AG/AgSentinelGuard.h"

#include <cmath>

using namespace ReplicaLiveBits;

class SentinelGuardCombatTest : public GameDependenciesTest {
protected:
	static constexpr LOT GUARD = 6366;
	static constexpr LOT STROMLING = 4712;
	static constexpr int32_t GUARD_COMBAT_AI = 8;
	static constexpr uint32_t GUARD_SKILL = 329;
	static constexpr uint32_t GUARD_SKILL_BEHAVIOR = 3845;
	static constexpr float FRAME = 1.0f / 30.0f;

	// The guard at 131.8, 377.2, -218.9 as the level file places it (turned -62.6 degrees about Y)
	const NiPoint3 guardPosition{ 131.8f, 377.2f, -218.9f };
	const NiQuaternion guardRotation{ 0.854f, 0.0f, -0.52f, 0.0f };

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		for (const auto* const table : {
			"ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER)",
			"Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL)",
			"Factions (faction INTEGER, enemyList TEXT)",
			"BaseCombatAIComponent (id INTEGER, aggroRadius REAL, tetherSpeed REAL, pursuitSpeed REAL, softTetherRadius REAL, hardTetherRadius REAL, minRoundLength REAL, maxRoundLength REAL, combatRoundLength REAL)",
			"BehaviorTemplate (behaviorID INTEGER, templateID INTEGER, effectID INTEGER, effectHandle TEXT)",
			"BehaviorParameter (behaviorID INTEGER, parameterID TEXT, value REAL)",
			}) {
			CDClientDatabase::ExecuteDML(std::string("CREATE TABLE IF NOT EXISTS ") + table + ";");
		}
		// Its BaseCombatAIComponent row (aggroRadius NULL: the level config's 19)
		CDClientDatabase::ExecuteDML("INSERT INTO BaseCombatAIComponent VALUES (8, NULL, 0.0, 0.0, 60.0, 60.0, 0.5, 0.7, 0.6);");
		// Skill 329: an NPC combat skill (max range 60; the area of effect under it is left out)
		CDClientDatabase::ExecuteDML("INSERT INTO BehaviorTemplate VALUES (3845, 52, 0, '');");
		CDClientDatabase::ExecuteDML("INSERT INTO BehaviorParameter VALUES (3845, 'behavior 1', 0), (3845, 'max range', 60), (3845, 'min range', 0), (3845, 'npc skill time', 0.25);");
		CDClientManager::GetEntriesMutable<CDBehaviorTemplateTable>().clear();
		CDBehaviorTemplateTable::Instance().LoadValuesFromDatabase();
		CDBehaviorParameterTable::Instance().LoadValuesFromDatabase();
		Behavior::Cache.erase(GUARD_SKILL_BEHAVIOR);
		CDSkillBehavior skill{};
		skill.skillID = GUARD_SKILL;
		skill.behaviorID = GUARD_SKILL_BEHAVIOR;
		skill.cooldown = 0.5f;
		CDClientManager::GetEntriesMutable<CDSkillBehaviorTable>().insert_or_assign(GUARD_SKILL, skill);
		CDClientManager::GetEntriesMutable<CDObjectSkillsTable>().push_back({ .objectTemplate = GUARD, .skillID = GUARD_SKILL, .castOnType = 0, .AICombatWeight = 100 });
	}

	void TearDown() override {
		std::erase_if(CDClientManager::GetEntriesMutable<CDObjectSkillsTable>(), [](const auto& entry) { return entry.objectTemplate == GUARD; });
		CDClientManager::GetEntriesMutable<CDSkillBehaviorTable>().erase(GUARD_SKILL);
		CDClientManager::GetEntriesMutable<CDBehaviorTemplateTable>().clear();
		CDClientManager::GetEntriesMutable<CDBehaviorParameterTable>().clear();
		Behavior::Cache.erase(GUARD_SKILL_BEHAVIOR);
		TearDownDependencies();
	}

	// The guard as the server loads it: its components in the client's order (with the movement AI its script gives
	// it), faction 55 against the stromlings' 4, the level config's aggro radius, and its script started
	Entity* MakeGuard() {
		auto guardInfo = info;
		guardInfo.lot = GUARD;
		guardInfo.pos = guardPosition;
		guardInfo.rot = guardRotation;
		auto* const guard = Game::entityManager->CreateEntity(guardInfo, nullptr, nullptr, false, 0x4000000000d1001LL);
		guard->SetVar<float>(u"aggroRadius", 19.0f);
		guard->AddComponent<ControllablePhysicsComponent>(-1);
		auto* const destroyable = guard->AddComponent<DestroyableComponent>(-1);
		destroyable->AddFactionNoLookup(55);
		destroyable->AddEnemyFaction(4);
		// Its DestructibleComponent row: 1 life
		destroyable->SetMaxHealth(1.0f);
		destroyable->SetHealth(1);
		guard->AddComponent<MovementAIComponent>(0, MovementAIInfo{});
		guard->AddComponent<ScriptComponent>(-1, "", false)->SetScript(CppScripts::GetScript(guard, "scripts\\ai\\AG\\L_AG_SENTINEL_GUARD.lua"));
		guard->AddComponent<SkillComponent>(-1);
		auto* const ai = guard->AddComponent<BaseCombatAIComponent>(GUARD_COMBAT_AI);
		ai->LoadDataFromTemplate();
		ai->LoadConfigData();
		ai->Startup();
		guard->GetScript()->OnStartup(guard);
		return guard;
	}

	// A stromling (faction 4) with its body, which the guard's aggro sensor sees
	Entity* MakeStromling(const NiPoint3& position) {
		auto stromlingInfo = info;
		stromlingInfo.lot = STROMLING;
		stromlingInfo.pos = position;
		auto* const stromling = Game::entityManager->CreateEntity(stromlingInfo, nullptr, nullptr, false, 0x4000000000d1002LL);
		stromling->AddComponent<ControllablePhysicsComponent>(-1);
		auto* const destroyable = stromling->AddComponent<DestroyableComponent>(-1);
		destroyable->AddFactionNoLookup(4);
		destroyable->SetMaxHealth(1.0f);
		destroyable->SetHealth(1);
		stromling->AddComponent<BaseCombatAIComponent>(-1)->LoadConfigData();
		return stromling;
	}

	// The world loop for the guard: physics, then its combat AI and movement AI
	static void Tick(Entity* guard, const float seconds) {
		for (float time = 0.0f; time < seconds; time += FRAME) {
			dpWorld::StepWorld(FRAME);
			guard->GetComponent<BaseCombatAIComponent>()->Run(FRAME);
			guard->GetComponent<MovementAIComponent>()->Run(FRAME);
		}
	}

	static void ExpectRotation(const NiQuaternion& actual, const NiQuaternion& expected) {
		EXPECT_NEAR(actual.w, expected.w, 1e-3f);
		EXPECT_NEAR(actual.x, expected.x, 1e-3f);
		EXPECT_NEAR(actual.y, expected.y, 1e-3f);
		EXPECT_NEAR(actual.z, expected.z, 1e-3f);
	}

	// The rotation as the controllable physics block writes it (x, y, z, w)
	static std::string RotationBits(const NiQuaternion& rotation) {
		RakNet::BitStream stream;
		stream.Write(rotation.x);
		stream.Write(rotation.y);
		stream.Write(rotation.z);
		stream.Write(rotation.w);
		return Of(stream);
	}
};

// No enemy near: after its spawn stuns it stands where it was placed, turned as placed, and its physics block sends
// that rotation. Ending the spawn stun used to turn it to look at the point it stands on, a rotation about no axis.
TEST_F(SentinelGuardCombatTest, GuardKeepsItsPlacedRotation) {
	auto* const guard = MakeGuard();
	Tick(guard, 5.0f);
	ExpectRotation(guard->GetRotation(), guardRotation);
	EXPECT_EQ(guard->GetPosition(), guardPosition);
	EXPECT_EQ(guard->GetComponent<BaseCombatAIComponent>()->GetTarget(), LWOOBJID_EMPTY);
	EXPECT_NE(Serialized(*guard->GetComponent<ControllablePhysicsComponent>(), true).find(RotationBits(guardRotation)), std::string::npos);
}

// A stromling 10 units in front of it: the guard targets it, turns to face it without moving, and casts skill 329 at
// it (EchoStartSkill with the stromling as the target); its combat AI block sends the aggro state and the target.
TEST_F(SentinelGuardCombatTest, GuardTurnsToAndShootsAStromlingInRange) {
	auto* const guard = MakeGuard();
	Tick(guard, 3.0f);
	auto* const server = static_cast<dServerMock*>(Game::server);
	server->ClearSentPackets();

	const NiPoint3 stromlingPosition{ guardPosition.x - 8.0f, guardPosition.y, guardPosition.z + 6.0f };
	auto* const stromling = MakeStromling(stromlingPosition);
	Tick(guard, 1.0f);

	auto* const ai = guard->GetComponent<BaseCombatAIComponent>();
	EXPECT_EQ(ai->GetTarget(), stromling->GetObjectID());
	ExpectRotation(guard->GetRotation(), QuatUtils::LookAt(guardPosition, stromlingPosition));
	EXPECT_EQ(guard->GetPosition(), guardPosition);

	const auto casts = GameMessageTestUtils::SentGameMessages<GameMessages::EchoStartSkill>(server->GetSentPackets());
	ASSERT_FALSE(casts.empty());
	EXPECT_EQ(casts.front().target, guard->GetObjectID());
	EXPECT_EQ(casts.front().skillID, GUARD_SKILL);
	EXPECT_EQ(casts.front().optionalTargetID, stromling->GetObjectID());

	// The combat AI block: written, then state aggro (1) and the stromling
	RakNet::BitStream expected;
	expected.Write(true);
	expected.Write(AiState::aggro);
	expected.Write(stromling->GetObjectID());
	ai->SetState(AiState::aggro);
	ai->SetTarget(LWOOBJID_EMPTY);
	ai->SetTarget(stromling->GetObjectID());
	EXPECT_EQ(Serialized(*ai), Of(expected));
}

// Out of its aggro radius (25 units away) a stromling is left alone and the guard keeps facing as placed
TEST_F(SentinelGuardCombatTest, GuardIgnoresAStromlingOutOfRange) {
	auto* const guard = MakeGuard();
	Tick(guard, 3.0f);
	MakeStromling({ guardPosition.x - 25.0f, guardPosition.y, guardPosition.z });
	Tick(guard, 1.0f);
	EXPECT_EQ(guard->GetComponent<BaseCombatAIComponent>()->GetTarget(), LWOOBJID_EMPTY);
	ExpectRotation(guard->GetRotation(), guardRotation);
}

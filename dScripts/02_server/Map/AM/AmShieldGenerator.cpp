#include "AmShieldGenerator.h"
#include "EntityManager.h"
#include "DestroyableComponent.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "EntityInfo.h"
#include "MovementAIComponent.h"
#include "BaseCombatAIComponent.h"
#include "SkillComponent.h"

void AmShieldGenerator::OnStartup(Entity* self) {
	// Enemies (the client group table: 10 sees group 12) and players (1 sees group 10), like live
	self->SetProximityRadius(20, "shield", 10);
	self->SetProximityRadius(21, "buffer", 1);

	StartShield(self);
}

void AmShieldGenerator::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AmShieldGenerator::OnProximityUpdate>();
	registrar.Register<&AmShieldGenerator::OnDie>();
	registrar.Register<&AmShieldGenerator::OnTimerDone>();
}

void AmShieldGenerator::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	auto* destroyableComponent = entering->GetComponent<DestroyableComponent>();

	if (status == "ENTER" && name == "shield") {
		if (destroyableComponent->HasFaction(4)) {
			EnemyEnteredShield(self, entering);
		}
	}

	if (name != "buffer" || !entering->IsPlayer()) {
		return;
	}

	auto entitiesInProximity = self->GetVar<std::vector<LWOOBJID>>(u"Players");

	if (status == "ENTER") {
		const auto& iter = std::find(entitiesInProximity.begin(), entitiesInProximity.end(), entering->GetObjectID());

		if (iter == entitiesInProximity.end()) {
			entitiesInProximity.push_back(entering->GetObjectID());
		}
	} else if (status == "LEAVE") {
		const auto& iter = std::find(entitiesInProximity.begin(), entitiesInProximity.end(), entering->GetObjectID());

		if (iter != entitiesInProximity.end()) {
			entitiesInProximity.erase(iter);
		}
	}

	self->SetVar<std::vector<LWOOBJID>>(u"Players", entitiesInProximity);
}

void AmShieldGenerator::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	self->CancelAllTimers();

	auto* child = Game::entityManager->GetEntity(self->GetVar<LWOOBJID>(u"Child"));

	if (child != nullptr) {
		child->Kill();
	}
}

void AmShieldGenerator::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "BuffPlayers") {
		BuffPlayers(self);

		self->AddTimer("BuffPlayers", 3.0f);
	} else if (timerName == "PlayFX") {
		GameMessages::PlayFXEffect(self->GetObjectID(), 5351, u"generatorOn", "generatorOn").Send(UNASSIGNED_SYSTEM_ADDRESS);

		self->AddTimer("PlayFX", 1.5f);
	} else if (timerName == "RefreshEnemies") {
		auto enemiesInProximity = self->GetVar<std::vector<LWOOBJID>>(u"Enemies");

		for (const auto enemyID : enemiesInProximity) {
			auto* enemy = Game::entityManager->GetEntity(enemyID);

			if (enemy != nullptr) {
				EnemyEnteredShield(self, enemy);
			}
		}

		self->AddTimer("RefreshEnemies", 1.5f);
	}
}

void AmShieldGenerator::StartShield(Entity* self) {
	self->AddTimer("PlayFX", 1.5f);
	self->AddTimer("BuffPlayers", 3.0f);
	self->AddTimer("RefreshEnemies", 1.5f);

	const auto myPos = self->GetPosition();
	const auto myRot = self->GetRotation();

	EntityInfo info{};
	info.lot = 13111;
	info.pos = myPos;
	info.rot = myRot;
	info.spawnerID = self->GetObjectID();

	auto* child = Game::entityManager->CreateEntity(info);

	self->SetVar(u"Child", child->GetObjectID());

	BuffPlayers(self);
}

void AmShieldGenerator::BuffPlayers(Entity* self) {
	auto* skillComponent = self->GetComponent<SkillComponent>();

	if (skillComponent == nullptr) {
		return;
	}

	auto entitiesInProximity = self->GetVar<std::vector<LWOOBJID>>(u"Players");

	for (const auto playerID : entitiesInProximity) {
		auto* player = Game::entityManager->GetEntity(playerID);

		if (player == nullptr) {
			return;
		}

		skillComponent->CalculateBehavior(1200, 27024, playerID, true);
	}
}

void AmShieldGenerator::EnemyEnteredShield(Entity* self, Entity* intruder) {
	auto* baseCombatAIComponent = intruder->GetComponent<BaseCombatAIComponent>();
	auto* movementAIComponent = intruder->GetComponent<MovementAIComponent>();

	if (baseCombatAIComponent == nullptr || movementAIComponent == nullptr) {
		return;
	}

	// Knock the enemy back the way it came
	auto dir = QuatUtils::Forward(intruder->GetRotation()) * -1;
	dir.y += 15;
	dir.x *= 50;
	dir.z *= 50;

	if (NiPoint3::DistanceSquared(self->GetPosition(), intruder->GetPosition()) < 20 * 20) {
		movementAIComponent->Knockback(dir);
	}

	// Forget the players so it doesn't just run into the shield again
	baseCombatAIComponent->ClearThreat();
}

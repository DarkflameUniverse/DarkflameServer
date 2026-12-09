#include "EnemyRoninSpawner.h"
#include "SkillComponent.h"
#include "RenderComponent.h"
#include "EntityInfo.h"
#include "EntityManager.h"

void EnemyRoninSpawner::OnStartup(Entity* self) {
	self->SetProximityRadius(15, "ronin");
}

void EnemyRoninSpawner::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&EnemyRoninSpawner::OnTimerDone>();
	registrar.Register<&EnemyRoninSpawner::OnProximityUpdate>();
	registrar.Register<&EnemyRoninSpawner::OnHit>();
}

void EnemyRoninSpawner::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "hatchTime") {
		auto* renderComponent = self->GetComponent<RenderComponent>();

		if (renderComponent != nullptr) {
			renderComponent->PlayEffect(644, u"create", "BurstFX1");
		}

		EntityInfo info{};
		info.lot = 7815;
		info.pos = self->GetPosition();
		info.rot = self->GetRotation();
		info.spawnerID = self->GetObjectID();

		auto* spawnedEntity = Game::entityManager->CreateEntity(info);

		if (spawnedEntity == nullptr) {
			return;
		}

		Game::entityManager->ConstructEntity(spawnedEntity);

		spawnedEntity->AddCallbackTimer(60, [spawnedEntity]() {
			spawnedEntity->Smash(spawnedEntity->GetObjectID());
			});

		self->Smash(self->GetObjectID());
	}
}

void EnemyRoninSpawner::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (entering->IsPlayer() && name == "ronin" && status == "ENTER" && !self->GetVar<bool>(u"hatching")) {
		StartHatching(self);

		auto* skillComponent = self->GetComponent<SkillComponent>();

		if (skillComponent != nullptr) {
			skillComponent->CalculateBehavior(305, 3568, LWOOBJID_EMPTY);
		}
	}
}

void EnemyRoninSpawner::OnHit(Entity* self, GameMessages::OnHit& msg) {
	[[maybe_unused]] Entity* attacker = msg.attacker;
	if (!self->GetVar<bool>(u"hatching")) {
		StartHatching(self);
	}
}

void EnemyRoninSpawner::StartHatching(Entity* self) {
	self->SetVar(u"hatching", true);

	auto* renderComponent = self->GetComponent<RenderComponent>();

	if (renderComponent != nullptr) {
		renderComponent->PlayEffect(2260, u"rebuild_medium", "WakeUpFX1");
	}

	self->AddTimer("hatchTime", 2);
}

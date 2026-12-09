#include "FvRacePillarABCServer.h"
#include "EntityManager.h"
#include "RenderComponent.h"
#include "RacingControlComponent.h"

void FvRacePillarABCServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvRacePillarABCServer::OnCollisionPhantom>();
	registrar.Register<&FvRacePillarABCServer::OnTimerDone>();
}

void FvRacePillarABCServer::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	if (!target) return;

	const auto racingControllers = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::RACING_CONTROL);
	if (racingControllers.empty()) return;

	auto* racingControlComponent = racingControllers[0]->GetComponent<RacingControlComponent>();
	if (!racingControlComponent) return;

	const auto* player = racingControlComponent->GetPlayerData(target->GetObjectID());
	if (!player || player->lap != 1) return;

	PlayAnimation("crumble", "pillars", m_PillarA);
	PlayAnimation("roar", "dragon", m_Dragon);

	self->AddTimer("PillarBFall", 2.5f);
	self->AddTimer("PillarCFall", 3.7f);
	self->AddTimer("DeleteObject", 3.8f);
}

void FvRacePillarABCServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "PillarBFall") {
		PlayAnimation("crumble", "pillars", m_PillarB);
	} else if (timerName == "PillarCFall") {
		PlayAnimation("crumble", "pillars", m_PillarC);
	} else if (timerName == "DeleteObject") {
		Game::entityManager->DestroyEntity(self);
	}
}


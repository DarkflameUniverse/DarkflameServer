#include "AgMonumentLaserServer.h"
#include "EntityManager.h"

void AgMonumentLaserServer::OnStartup(Entity* self) {
	auto lasers = Game::entityManager->GetEntitiesInGroup(self->GetVarAsString(u"volGroup"));
	for (auto laser : lasers) {
		if (laser) laser->SetBoolean(u"active", true);
	}
}

void AgMonumentLaserServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgMonumentLaserServer::OnDie>();
}

void AgMonumentLaserServer::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	auto lasers = Game::entityManager->GetEntitiesInGroup(self->GetVarAsString(u"volGroup"));
	for (auto laser : lasers) {
		if (laser) laser->SetBoolean(u"active", false);
	}
}


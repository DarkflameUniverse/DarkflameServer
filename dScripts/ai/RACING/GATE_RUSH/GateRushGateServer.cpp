#include "GateRushGateServer.h"

#include "Entity.h"
#include "EntityManager.h"

void GateRushGateServer::OnStartup(Entity* self) {
	auto* const zoneControl = Game::entityManager->GetZoneControlEntity();
	if (zoneControl) zoneControl->NotifyObject(self, "AddGate");
}

void GateRushGateServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GateRushGateServer::OnDie>();
}

void GateRushGateServer::OnDie(Entity* self, GameMessages::DieEvent& event) {
	auto* const zoneControl = Game::entityManager->GetZoneControlEntity();
	if (zoneControl) zoneControl->NotifyObject(self, "RemoveGate");
}

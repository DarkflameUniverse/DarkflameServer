#include "TriggerAmbush.h"

#include "dZoneManager.h"
#include "SpawnerMessages.h"

void TriggerAmbush::OnStartup(Entity* self) {
	self->SetProximityRadius(20, "ambush");
}

void TriggerAmbush::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&TriggerAmbush::OnProximityUpdate>();
	registrar.Register<&TriggerAmbush::OnTimerDone>();
}

void TriggerAmbush::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (name != "ambush" || status != "ENTER" || !entering->IsPlayer()) return;

	if (self->GetVar<bool>(u"triggered")) return;

	self->SetVar(u"triggered", true);

	const auto spawners = Game::zoneManager->GetSpawnerIDsByName("Ambush");

	for (const auto spawner : spawners) {
		GameMessages::SpawnerActivate().Send(spawner);
	}

	self->AddTimer("TriggeredTimer", 45);
}

void TriggerAmbush::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName != "TriggeredTimer") return;

	self->SetVar(u"triggered", false);

	const auto spawners = Game::zoneManager->GetSpawnerIDsByName("Ambush");

	for (const auto spawner : spawners) {
		GameMessages::SpawnerReset().Send(spawner);

		GameMessages::SpawnerDeactivate().Send(spawner);
	}
}

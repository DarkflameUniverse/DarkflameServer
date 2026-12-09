#include "NtVentureSpeedPadServer.h"
#include "SkillComponent.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"

void NtVentureSpeedPadServer::OnStartup(Entity* self) {
	self->SetProximityRadius(3, "speedboost");
}


void NtVentureSpeedPadServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtVentureSpeedPadServer::OnProximityUpdate>();
}

void NtVentureSpeedPadServer::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (name != "speedboost" || !entering->IsPlayer() || status != "ENTER") {
		return;
	}

	auto* player = entering;

	auto* missionComponent = player->GetComponent<MissionComponent>();

	if (missionComponent != nullptr) {
		missionComponent->Progress(eMissionTaskType::SCRIPT, self->GetLOT());
	}

	auto* skillComponent = player->GetComponent<SkillComponent>();

	if (skillComponent != nullptr) {
		skillComponent->CalculateBehavior(927, 18913, player->GetObjectID(), true);
	}
}

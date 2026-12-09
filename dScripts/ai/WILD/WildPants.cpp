#include "WildPants.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

void WildPants::OnStartup(Entity* self) {
	self->SetProximityRadius(5, "scardyPants");
}

void WildPants::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&WildPants::OnProximityUpdate>();
}

void WildPants::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (status == "ENTER") GameMessages::PlayAnimation(self->GetObjectID(), u"scared").Send(UNASSIGNED_SYSTEM_ADDRESS);
}

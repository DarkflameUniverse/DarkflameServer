#include "AgMonumentBirds.h"
#include "GameMessages.h"
#include "Entity.h"
#include "RenderComponent.h"
#include "EntityManager.h"

//--------------------------------------------------------------
//Makes the ag birds fly away when you get close and smashes them.
//Created mrb... 6 / 3 / 11
//Ported Max 20/07/2020
//--------------------------------------------------------------

void AgMonumentBirds::OnStartup(Entity* self) {
	self->SetProximityRadius(flyRadius, "MonumentBirds");
}

void AgMonumentBirds::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgMonumentBirds::OnProximityUpdate>();
	registrar.Register<&AgMonumentBirds::OnTimerDone>();
}

void AgMonumentBirds::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (self->GetVar<bool>(u"IsFlying")) return;

	if (name == "MonumentBirds" && status == "ENTER") {
		self->AddTimer("killBird", 1.0f);
		RenderComponent::PlayAnimation(self, sOnProximityAnim);
		self->SetVar<bool>(u"IsFlying", true);
		self->SetVar<LWOOBJID>(u"PlayerID", entering->GetObjectID());
	}
}

void AgMonumentBirds::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName != "killBird") return;

	auto* player = Game::entityManager->GetEntity(self->GetVar<LWOOBJID>(u"PlayerID"));

	if (player == nullptr) return;

	self->ScheduleKillAfterUpdate(player);
}

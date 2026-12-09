#include "AgMonumentRaceGoal.h"
#include "EntityManager.h"


void AgMonumentRaceGoal::OnStartup(Entity* self) {
	self->SetProximityRadius(15, "RaceGoal");
}

void AgMonumentRaceGoal::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgMonumentRaceGoal::OnProximityUpdate>();
}

void AgMonumentRaceGoal::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (name == "RaceGoal" && entering && entering->IsPlayer() && status == "ENTER") {
		auto managers = Game::entityManager->GetEntitiesInGroup("race_manager");
		if (managers.empty() || !managers.at(0)) return;
		managers.at(0)->OnFireEventServerSide(entering, "course_finish");
	}
}

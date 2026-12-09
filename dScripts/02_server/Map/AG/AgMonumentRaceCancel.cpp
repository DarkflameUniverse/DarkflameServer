#include "AgMonumentRaceCancel.h"
#include "EntityManager.h"

void AgMonumentRaceCancel::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgMonumentRaceCancel::OnCollisionPhantom>();
}

void AgMonumentRaceCancel::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	auto managers = Game::entityManager->GetEntitiesInGroup("race_manager");
	if (!managers.empty()) {
		managers[0]->OnFireEventServerSide(target, "course_cancel");
	}
}

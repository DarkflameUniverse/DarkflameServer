#include "FvMaelstromCavalry.h"
#include "EntityManager.h"

void FvMaelstromCavalry::OnStartup(Entity* self) {
	for (const auto& group : self->GetGroups()) {
		const auto& objects = Game::entityManager->GetEntitiesInGroup(group);

		for (auto* obj : objects) {
			if (obj->GetLOT() != 8551) continue;

			obj->OnFireEventServerSide(self, "ISpawned");
		}
	}
}

void FvMaelstromCavalry::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvMaelstromCavalry::OnDie>();
}

void FvMaelstromCavalry::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	if (killer == nullptr) {
		return;
	}

	if (killer->GetLOT() != 8665) {
		return;
	}

	const auto& triggers = Game::entityManager->GetEntitiesInGroup("HorsemenTrigger");

	for (auto* trigger : triggers) {
		trigger->OnFireEventServerSide(self, "HorsemenDeath");
	}
}

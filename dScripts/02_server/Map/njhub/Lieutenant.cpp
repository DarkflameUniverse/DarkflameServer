#include "Lieutenant.h"
#include "SkillComponent.h"
#include "dZoneManager.h"
#include "SpawnerMessages.h"

void Lieutenant::OnStartup(Entity* self) {
	auto* skillComponent = self->GetComponent<SkillComponent>();

	if (skillComponent == nullptr) {
		return;
	}

	skillComponent->CalculateBehavior(1127, 24812, self->GetObjectID(), true);
}

void Lieutenant::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&Lieutenant::OnDie>();
}

void Lieutenant::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	const auto myLOT = self->GetLOT();

	std::string spawnerName;

	switch (myLOT) {
	case 16047:
		spawnerName = "EarthShrine_ERail";
		break;
	case 16050:
		spawnerName = "IceShrine_QBBouncer";
		break;
	case 16049:
		spawnerName = "LightningShrine_LRail";
		break;
	default:
		return;
	}

	const auto spawners = Game::zoneManager->GetSpawnerIDsByName(spawnerName);

	if (spawners.empty()) {
		return;
	}

	for (const auto spawner : spawners) {
		GameMessages::SpawnerReset().Send(spawner);
		GameMessages::SpawnerActivate().Send(spawner);
	}
}

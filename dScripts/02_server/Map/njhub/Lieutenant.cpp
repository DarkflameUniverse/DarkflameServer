#include "Lieutenant.h"
#include "DestroyableComponent.h"
#include "SkillComponent.h"
#include "dZoneManager.h"
#include "eStateChangeType.h"

void Lieutenant::OnStartup(Entity* self) {
	// Immune to knockbacks, interrupts and pulls
	auto* destroyableComponent = self->GetComponent<DestroyableComponent>();
	if (destroyableComponent) destroyableComponent->SetStatusImmunity(eStateChangeType::PUSH, false, false, true, true, false, false, false, false, true);

	auto* skillComponent = self->GetComponent<SkillComponent>();

	if (skillComponent == nullptr) {
		return;
	}

	skillComponent->CalculateBehavior(1127, 24812, self->GetObjectID(), true);
}

void Lieutenant::OnDie(Entity* self, Entity* killer) {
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

	const auto spawners = Game::zoneManager->GetSpawnersByName(spawnerName);

	if (spawners.empty()) {
		return;
	}

	for (auto* spawner : spawners) {
		spawner->Reset();
		spawner->Activate();
	}
}

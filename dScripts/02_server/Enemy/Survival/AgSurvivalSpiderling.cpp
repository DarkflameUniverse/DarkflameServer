#include "AgSurvivalSpiderling.h"
#include "BaseCombatAIComponent.h"
#include "DestroyableComponent.h"
#include "eStateChangeType.h"

void AgSurvivalSpiderling::OnStartup(Entity* self) {
	BaseWavesGenericEnemy::OnStartup(self);

	auto* combatAI = self->GetComponent<BaseCombatAIComponent>();
	if (combatAI != nullptr) {
		combatAI->SetStunImmune(true);
	}

	// Immune to knockbacks and pulls
	auto* destroyableComponent = self->GetComponent<DestroyableComponent>();
	if (destroyableComponent) destroyableComponent->SetStatusImmunity(eStateChangeType::PUSH, false, false, true, false, false, false, false, false, true);
}

uint32_t AgSurvivalSpiderling::GetPoints() {
	return 300;
}

#include "AgDarkSpiderling.h"
#include "BaseCombatAIComponent.h"
#include "DestroyableComponent.h"
#include "eStateChangeType.h"

void AgDarkSpiderling::OnStartup(Entity* self) {
	auto* combatAI = self->GetComponent<BaseCombatAIComponent>();
	if (combatAI != nullptr) {
		combatAI->SetStunImmune(true);
	}

	// Immune to knockbacks and pulls
	auto* destroyableComponent = self->GetComponent<DestroyableComponent>();
	if (destroyableComponent) destroyableComponent->SetStatusImmunity(eStateChangeType::PUSH, false, false, true, false, false, false, false, false, true);
}

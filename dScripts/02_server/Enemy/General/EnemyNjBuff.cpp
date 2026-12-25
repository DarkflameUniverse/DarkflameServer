#include "EnemyNjBuff.h"
#include "DestroyableComponent.h"
#include "SkillComponent.h"
#include "eStateChangeType.h"

void EnemyNjBuff::OnStartup(Entity* self) {
	// Immune to knockbacks, interrupts and pulls
	auto* destroyableComponent = self->GetComponent<DestroyableComponent>();
	if (destroyableComponent) destroyableComponent->SetStatusImmunity(eStateChangeType::PUSH, false, false, true, true, false, false, false, false, true);

	auto* skillComponent = self->GetComponent<SkillComponent>();

	if (skillComponent == nullptr) {
		return;
	}

	skillComponent->CalculateBehavior(1127, 24812, self->GetObjectID(), true);
}

#include "NinjagoPlayerBattlePetStunImmunity.h"

#include "ControllablePhysicsComponent.h"
#include "DestroyableComponent.h"
#include "SkillComponent.h"
#include "eStateChangeType.h"

void NinjagoPlayerBattlePetStunImmunity::OnStartup(Entity* self) {
	// The strongest player Ninjago buff, so enemy Ninjago skills react to the pet
	auto* skillComponent = self->GetComponent<SkillComponent>();
	if (skillComponent) skillComponent->CalculateBehavior(1491, 36809, self->GetObjectID(), true);

	auto* controllablePhysicsComponent = self->GetComponent<ControllablePhysicsComponent>();
	if (controllablePhysicsComponent) controllablePhysicsComponent->SetStunImmunity(eStateChangeType::PUSH, self->GetObjectID(), true);

	// Immune to knockbacks, interrupts and pulls
	auto* destroyableComponent = self->GetComponent<DestroyableComponent>();
	if (destroyableComponent) destroyableComponent->SetStatusImmunity(eStateChangeType::PUSH, false, false, true, true, false, false, false, false, true);
}

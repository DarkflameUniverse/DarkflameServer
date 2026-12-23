#include "EquipmentTurret.h"

#include "DestroyableComponent.h"
#include "eStateChangeType.h"

void EquipmentTurret::OnStartup(Entity* self) {
	// Immune to knockbacks and pulls
	auto* destroyableComponent = self->GetComponent<DestroyableComponent>();
	if (destroyableComponent) destroyableComponent->SetStatusImmunity(eStateChangeType::PUSH, false, false, true, false, false, false, false, false, true);
}

#include "NjLightningPetServer.h"
#include "PetComponent.h"

void NjLightningPetServer::OnStartup(Entity* self) {
	// IsPetWild: only a pet nobody owns (an object without a pet, like the statue, is not wild)
	auto* const petComponent = self->GetComponent<PetComponent>();
	if (!petComponent || petComponent->GetOwnerId() != LWOOBJID_EMPTY) return;

	petComponent->SetPreconditions("357");
	PetFromObjectServer::OnStartup(self);
}

#pragma once
#include "PetFromObjectServer.h"

// L_LIGHTNING_PET_SERVER: the Ninjago lightning dragon pet (and, by its template, the lightning pet statue); a wild one
// needs the precondition that asks for a Shocko Taco to tame it
class NjLightningPetServer : public PetFromObjectServer {
	void OnStartup(Entity* self) override;
};

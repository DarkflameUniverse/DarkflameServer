#include "VehicleDeathTriggerWaterServer.h"

#include "PossessorComponent.h"
#include "RacingControlComponent.h"

void VehicleDeathTriggerWaterServer::OnCollisionPhantom(Entity* self, Entity* target) {
	if (target->IsPlayer() && !target->GetIsDead()) {
		for (auto* const race : RacingControlComponent::All()) race->OnRequestDie(target, u"death_water");
	}
}

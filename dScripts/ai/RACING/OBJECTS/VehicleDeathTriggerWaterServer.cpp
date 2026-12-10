#include "VehicleDeathTriggerWaterServer.h"
#include "EntityManager.h"

#include "PossessorComponent.h"
#include "RacingControlComponent.h"

void VehicleDeathTriggerWaterServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&VehicleDeathTriggerWaterServer::OnCollisionPhantom>();
}

void VehicleDeathTriggerWaterServer::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	if (target->IsPlayer() && !target->GetIsDead()) {
		for (auto* const race : RacingControlComponent::All()) race->OnRequestDie(target, u"death_water");
	}
}

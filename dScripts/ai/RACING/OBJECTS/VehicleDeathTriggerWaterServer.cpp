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
		const std::vector<Entity*> racingControllers = Game::entityManager->GetEntitiesByComponent(RacingControlComponent::ComponentType);
		for (auto* const racingController : racingControllers) {
			auto* racingControlComponent = racingController->GetComponent<RacingControlComponent>();
			if (racingControlComponent) {
				racingControlComponent->OnRequestDie(target, u"death_water");
			}
		}
	}
}

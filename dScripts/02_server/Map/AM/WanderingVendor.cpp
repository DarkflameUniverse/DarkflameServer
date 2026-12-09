#include "WanderingVendor.h"
#include "EntityManager.h"
#include "MovementAIComponent.h"
#include "ProximityMonitorComponent.h"
#include <ranges>

void WanderingVendor::OnStartup(Entity* self) {
	auto movementAIComponent = self->GetComponent<MovementAIComponent>();
	if (!movementAIComponent) return;
	self->SetProximityRadius(10, "playermonitor");
}

void WanderingVendor::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&WanderingVendor::OnProximityUpdate>();
	registrar.Register<&WanderingVendor::OnTimerDone>();
}

void WanderingVendor::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (status == "ENTER" && entering->IsPlayer()) {
		auto movementAIComponent = self->GetComponent<MovementAIComponent>();
		if (!movementAIComponent) return;
		movementAIComponent->Pause();
		self->CancelTimer("startWalking");
	} else if (status == "LEAVE") {
		auto* proximityMonitorComponent = self->GetComponent<ProximityMonitorComponent>();
		if (!proximityMonitorComponent) self->AddComponent<ProximityMonitorComponent>(-1);

		const auto proxObjs = proximityMonitorComponent->GetProximityObjects("playermonitor");
		bool foundPlayer = false;
		for (const auto id : proxObjs) {
			auto* entity = Game::entityManager->GetEntity(id);
			if (entity && entity->IsPlayer()) {
				foundPlayer = true;
				break;
			}
		}

		if (!foundPlayer) self->AddTimer("startWalking", 1.5);
	}
}

void WanderingVendor::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "startWalking") {
		auto movementAIComponent = self->GetComponent<MovementAIComponent>();
		if (!movementAIComponent) return;
		movementAIComponent->Resume();
	}
}

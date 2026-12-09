#include "WblRobotCitizen.h"
#include "MovementAIComponent.h"
#include "RenderComponent.h"

void WblRobotCitizen::OnStartup(Entity* self) {
	auto movementAIComponent = self->GetComponent<MovementAIComponent>();
	if (!movementAIComponent) return;
}

void WblRobotCitizen::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&WblRobotCitizen::OnUse>();
	registrar.Register<&WblRobotCitizen::OnTimerDone>();
}

void WblRobotCitizen::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto movementAIComponent = self->GetComponent<MovementAIComponent>();
	if (movementAIComponent) movementAIComponent->Pause();
	auto face = QuatUtils::LookAt(self->GetPosition(), user->GetPosition());
	self->SetRotation(face);
	auto timer = RenderComponent::PlayAnimation(self, "wave", 0.4f);
	self->AddTimer("animation time", timer);
}

void WblRobotCitizen::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	auto movementAIComponent = self->GetComponent<MovementAIComponent>();
	if (!movementAIComponent) return;
	movementAIComponent->Resume();
}

#include "WildAmbients.h"
#include "GameMessages.h"
#include "RenderComponent.h"

void WildAmbients::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&WildAmbients::OnUse>();
}

void WildAmbients::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	RenderComponent::PlayAnimation(self, u"interact");
}

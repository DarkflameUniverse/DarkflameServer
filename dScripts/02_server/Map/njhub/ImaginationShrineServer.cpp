#include "ImaginationShrineServer.h"
#include "QuickBuildComponent.h"

void ImaginationShrineServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	BaseInteractDropLootServer::RegisterMessages(registrar);
	registrar.Register<&ImaginationShrineServer::OnUse>();
}

void ImaginationShrineServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	// If the rebuild component is complete, use the shrine
	auto* quickBuildComponent = self->GetComponent<QuickBuildComponent>();

	if (quickBuildComponent == nullptr) {
		return;
	}

	if (quickBuildComponent->GetState() == eQuickBuildState::COMPLETED) {
		// Use the shrine
		BaseUse(self, user);
	}
}

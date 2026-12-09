#include "FireTempleBossActivatorsServer.h"
#include "Entity.h"
#include "EntityManager.h"
#include "QuickBuildComponent.h"
#include "eQuickBuildState.h"

void FireTempleBossActivatorsServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	NjRailActivatorsServer::RegisterMessages(registrar);
	registrar.Register<&FireTempleBossActivatorsServer::OnUse>();
}

void FireTempleBossActivatorsServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* const quickBuild = self->GetComponent<QuickBuildComponent>();
	if (quickBuild && quickBuild->GetState() != eQuickBuildState::COMPLETED) return;
	NjRailActivatorsServer::OnUse(self, event);
	const auto node = self->GetVarAs<int32_t>(u"spawner_node_id");
	for (auto* const manager : Game::entityManager->GetEntitiesInGroup("BossManager")) {
		if (manager) manager->NotifyObject(self, "ActivatorUsed", node);
	}
}

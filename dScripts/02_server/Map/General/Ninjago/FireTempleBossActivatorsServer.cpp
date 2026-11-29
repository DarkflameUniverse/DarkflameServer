#include "FireTempleBossActivatorsServer.h"
#include "Entity.h"
#include "EntityManager.h"
#include "QuickBuildComponent.h"
#include "eQuickBuildState.h"

void FireTempleBossActivatorsServer::OnUse(Entity* self, Entity* user) {
	auto* const quickBuild = self->GetComponent<QuickBuildComponent>();
	if (quickBuild && quickBuild->GetState() != eQuickBuildState::COMPLETED) return;
	NjRailActivatorsServer::OnUse(self, user);
	const auto node = self->GetVarAs<int32_t>(u"spawner_node_id");
	for (auto* const manager : Game::entityManager->GetEntitiesInGroup("BossManager")) {
		if (manager) manager->NotifyObject(self, "ActivatorUsed", node);
	}
}

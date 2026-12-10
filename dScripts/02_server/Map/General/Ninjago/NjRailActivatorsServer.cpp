#include "NjRailActivatorsServer.h"
#include "FlagComponent.h"
#include "BaseCombatAIComponent.h"
#include "EntityManager.h"
#include "QuickBuildComponent.h"
#include "Character.h"
#include "eReplicaComponentType.h"

// L_RAIL_ACTIVATORS_SERVER ActivatorUse: a quick build rail works once built; the rider leaves every threat list
// and, when the activator has a RailFlagNum, gets that flag
void NjRailActivatorsServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	NjRailPostServer::RegisterMessages(registrar);
	registrar.Register<&NjRailActivatorsServer::OnUse>();
}

void NjRailActivatorsServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* quickBuildComponent = self->GetComponent<QuickBuildComponent>();
	if (quickBuildComponent != nullptr && quickBuildComponent->GetState() != eQuickBuildState::COMPLETED) return;

	const auto userID = user->GetObjectID();
	for (auto* enemy : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::BASE_COMBAT_AI)) {
		auto* combatAI = enemy ? enemy->GetComponent<BaseCombatAIComponent>() : nullptr;
		if (!combatAI) continue;
		combatAI->SetThreat(userID, 0.0f);
		if (combatAI->GetTarget() == userID) combatAI->SetTarget(LWOOBJID_EMPTY);
	}

	if (!self->HasVar(u"RailFlagNum")) return;
	auto* const flagComponent = user->GetComponent<FlagComponent>();
	if (flagComponent != nullptr) flagComponent->SetFlag(self->GetVar<int32_t>(u"RailFlagNum"), true);
}

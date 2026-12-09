#include "EnemyClearThreat.h"
#include "EntityManager.h"

#include "BaseCombatAIComponent.h"
#include "PhysicsComponent.h"

void EnemyClearThreat::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&EnemyClearThreat::OnCollisionPhantom>();
}

void EnemyClearThreat::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	if (!target) return;

	const auto colGroup = target->GetCollisionGroup();
	if (colGroup == 12) { // enemy
		auto* const baseCombatAiComponent = target->GetComponent<BaseCombatAIComponent>();
		if (!baseCombatAiComponent) return;

		baseCombatAiComponent->ClearThreat();
		baseCombatAiComponent->ForceTether();
	} else if (colGroup == 10) { // player
		const auto enemies = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::BASE_COMBAT_AI);
		for (const auto& enemy : enemies) {
			auto* const baseCombatAiComponent = enemy->GetComponent<BaseCombatAIComponent>();
			if (!baseCombatAiComponent) continue;

			baseCombatAiComponent->IgnoreThreat(target->GetObjectID(), 3.0f);
		}
	} 
}

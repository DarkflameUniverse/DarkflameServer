#include "GfParrotCrash.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "SkillComponent.h"
#include "Entity.h"
#include "Logger.h"

void GfParrotCrash::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	// The object the player controls, which can be their mount
	const auto* const sender = Game::entityManager->GetEntity(event.senderID);
	if (!sender) return;

	auto* skillComponent = self.GetComponent<SkillComponent>();
	if (event.args == "Slow") {
		skillComponent->CalculateBehavior(m_SlowSkillID, m_SlowBehaviorID, sender->GetObjectID());
	} else if (event.args == "Unslow") {
		skillComponent->CalculateBehavior(m_UnslowSkillID, m_UnslowBehaviorID, sender->GetObjectID());
	}
}

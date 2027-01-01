#include "BurningTile.h"
#include "GameMessages.h"
#include "SkillComponent.h"

void BurningTile::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	if (event.args == "PlayerEntered") {
		auto* skillComponent = player.GetComponent<SkillComponent>();

		if (skillComponent == nullptr) {
			return;
		}

		skillComponent->CalculateBehavior(726, 11723, player.GetObjectID(), true);
	}
}

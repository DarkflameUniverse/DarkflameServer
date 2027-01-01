#include "PrWhistle.h"
#include "GameMessages.h"
#include "Character.h"
#include "Entity.h"

void PrWhistle::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	if (event.args == "unlockEmote") {
		auto* character = player.GetCharacter();

		if (character != nullptr) {
			character->UnlockEmote(115);
		}
	}
}

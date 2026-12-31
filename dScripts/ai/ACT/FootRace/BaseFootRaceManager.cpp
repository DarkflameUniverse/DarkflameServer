#include "BaseFootRaceManager.h"
#include "EntityManager.h"
#include "Character.h"
#include "Entity.h"
#include "GameMessages.h"

void BaseFootRaceManager::OnStartup(Entity* self) {
	// TODO: Add to FootRaceStarter group
}

void BaseFootRaceManager::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	const auto splitArguments = GeneralUtils::SplitString(event.args, '_');
	if (splitArguments.size() > 1) {

		const auto eventName = splitArguments[0];
		auto playerId = GeneralUtils::TryParse<LWOOBJID>(splitArguments[1]);
		if (!playerId) return;

		// Players can only race for themselves
		if (playerId.value() == player.GetObjectID()) {
			if (eventName == "updatePlayer") {
				UpdatePlayer(&self, player.GetObjectID());
			} else if (IsPlayerInActivity(&self, player.GetObjectID())) {
				if (eventName == "initialActivityScore") {
					auto* character = player.GetCharacter();
					if (character != nullptr) {
						character->SetPlayerFlag(115, true);
					}

					SetActivityScore(&self, player.GetObjectID(), 1);
				} else if (eventName == "updatePlayerTrue") {
					auto* character = player.GetCharacter();
					if (character != nullptr) {
						character->SetPlayerFlag(115, false);
					}

					UpdatePlayer(&self, player.GetObjectID(), true);
				} else if (eventName == "PlayerWon") {
					auto* character = player.GetCharacter();
					if (character != nullptr) {
						character->SetPlayerFlag(115, false);
						if (event.param2 != -1) // Certain footraces set a flag
							character->SetPlayerFlag(event.param2, true);
					}

					StopActivity(&self, player.GetObjectID(), 0, event.param1);
					SaveScore(&self, player.GetObjectID(), static_cast<float>(event.param1), static_cast<float>(event.param2), static_cast<float>(event.param3));
				}
			}
		}
	}
}

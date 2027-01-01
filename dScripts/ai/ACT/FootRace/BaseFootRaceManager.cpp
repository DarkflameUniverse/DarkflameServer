#include "BaseFootRaceManager.h"

#include <map>

#include "EntityManager.h"
#include "Character.h"
#include "Entity.h"
#include "GameMessages.h"

namespace {
	// The flag each foot race sets when it is finished, completedSetFlagNum in the client scripts. Most races have none.
	// not done in the live servers but done here because otherwise you could always set your own flags from the client.
	const std::map<LOT, uint32_t> g_completionFlags{
		{ 9983, 85 }, // Nimbus Station
		{ 12055, 116 }, // Frostburgh
		{ 12347, 117 }, // Venture Explorer
	};
}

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
						const auto completionFlag = g_completionFlags.find(self.GetLOT());
						if (completionFlag != g_completionFlags.end()) // Certain footraces set a flag
							character->SetPlayerFlag(completionFlag->second, true);
					}

					StopActivity(&self, player.GetObjectID(), 0, event.param1);
					SaveScore(&self, player.GetObjectID(), static_cast<float>(event.param1), static_cast<float>(event.param2), static_cast<float>(event.param3));
				}
			}
		}
	}
}

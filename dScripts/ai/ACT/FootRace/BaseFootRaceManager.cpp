#include "BaseFootRaceManager.h"
#include "FlagComponent.h"
#include "GeneralUtils.h"
#include "EntityManager.h"
#include "Character.h"
#include "Entity.h"

void BaseFootRaceManager::OnStartup(Entity* self) {
	// Other foot race objects find the starters through this group (L_ACT_BASE_FOOT_RACE.lua).
	self->AddToGroup("FootRaceStarter");
}

void BaseFootRaceManager::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	ActivityManager::RegisterMessages(registrar);
	registrar.Register<&BaseFootRaceManager::OnFireEventServerSide>();
}

void BaseFootRaceManager::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	const auto splitArguments = GeneralUtils::SplitString(args, '_');
	if (splitArguments.size() > 1) {

		const auto eventName = splitArguments[0];
		auto playerId = GeneralUtils::TryParse<LWOOBJID>(splitArguments[1]);
		if (!playerId) return;

		const auto player = Game::entityManager->GetEntity(playerId.value());

		if (player != nullptr) {
			if (eventName == "updatePlayer") {
				UpdatePlayer(self, player->GetObjectID());
			} else if (IsPlayerInActivity(self, player->GetObjectID())) {
				if (eventName == "initialActivityScore") {
					auto* const flagComponent = player->GetComponent<FlagComponent>();
					if (flagComponent != nullptr) {
						flagComponent->SetFlag(115, true);
					}

					SetActivityScore(self, player->GetObjectID(), 1);
				} else if (eventName == "updatePlayerTrue") {
					auto* const flagComponent = player->GetComponent<FlagComponent>();
					if (flagComponent != nullptr) {
						flagComponent->SetFlag(115, false);
					}

					UpdatePlayer(self, player->GetObjectID(), true);
				} else if (eventName == "PlayerWon") {
					auto* const flagComponent = player->GetComponent<FlagComponent>();
					if (flagComponent != nullptr) {
						flagComponent->SetFlag(115, false);
						if (param2 != -1) // Certain footraces set a flag
							flagComponent->SetFlag(param2, true);
					}

					StopActivity(self, player->GetObjectID(), 0, param1);
					SaveScore(self, player->GetObjectID(), static_cast<float>(param1), static_cast<float>(param2), static_cast<float>(param3));
				}
			}
		}
	}
}

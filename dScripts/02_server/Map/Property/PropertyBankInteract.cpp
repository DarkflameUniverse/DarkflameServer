#include "PropertyBankInteract.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "Amf3.h"
#include "Entity.h"

void PropertyBankInteract::OnStartup(Entity* self) {
	auto* zoneControl = Game::entityManager->GetZoneControlEntity();
	if (zoneControl != nullptr) {
		zoneControl->OnFireEvent(self, "CheckForPropertyOwner");
	}
}

void PropertyBankInteract::OnPlayerLoaded(Entity* self, Entity* player) {
	auto* zoneControl = Game::entityManager->GetZoneControlEntity();
	if (zoneControl != nullptr) {
		zoneControl->OnFireEvent(self, "CheckForPropertyOwner");
	}
}

void PropertyBankInteract::OnUse(Entity* self, Entity* user) {

	AMFArrayValue args;

	args.Insert("state", "bank");

	GameMessages::SendUIMessageServerToSingleClient(user, user->GetSystemAddress(), "pushGameState", args);

	GameMessages::SendNotifyClientObject(self->GetObjectID(), u"OpenBank", 0, 0, LWOOBJID_EMPTY,
		"", user->GetSystemAddress());
}

void PropertyBankInteract::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	if (event.args == "ToggleBank") {
		AMFArrayValue amfArgs;

		amfArgs.Insert("visible", false);

		GameMessages::SendUIMessageServerToSingleClient(&player, player.GetSystemAddress(), "ToggleBank", amfArgs);

		GameMessages::SendNotifyClientObject(self.GetObjectID(), u"CloseBank", 0, 0, LWOOBJID_EMPTY,
			"", player.GetSystemAddress());
	}
}

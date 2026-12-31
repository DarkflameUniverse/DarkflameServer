#include "BankInteractServer.h"
#include "GameMessages.h"
#include "Entity.h"
#include "Amf3.h"

void BankInteractServer::OnUse(Entity* self, Entity* user) {
	AMFArrayValue args;

	args.Insert("state", "bank");

	GameMessages::SendUIMessageServerToSingleClient(user, user->GetSystemAddress(), "pushGameState", args);
}

void BankInteractServer::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	if (event.args == "ToggleBank") {
		AMFArrayValue args;

		args.Insert("visible", false);

		GameMessages::SendUIMessageServerToSingleClient(&player, player.GetSystemAddress(), "ToggleBank", args);

		GameMessages::SendNotifyClientObject(self.GetObjectID(), u"CloseBank", 0, 0, LWOOBJID_EMPTY, "", player.GetSystemAddress());
	}
}

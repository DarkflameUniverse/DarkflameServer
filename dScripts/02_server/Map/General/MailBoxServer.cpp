#include "MailBoxServer.h"
#include "Amf3.h"
#include "GameMessages.h"
#include "Entity.h"

void MailBoxServer::OnUse(Entity* self, Entity* user) {
	AMFArrayValue args;

	args.Insert("state", "Mail");

	GameMessages::SendUIMessageServerToSingleClient(user, user->GetSystemAddress(), "pushGameState", args);
}

void MailBoxServer::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	if (event.args == "toggleMail") {
		AMFArrayValue args;
		args.Insert("visible", false);
		GameMessages::SendUIMessageServerToSingleClient(&player, player.GetSystemAddress(), "ToggleMail", args);
	}
}

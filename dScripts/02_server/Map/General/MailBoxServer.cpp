#include "MailBoxServer.h"
#include "GeneralUtils.h"
#include "Amf3.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "Entity.h"

void MailBoxServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&MailBoxServer::OnUse>();
	registrar.Register<&MailBoxServer::OnFireEventServerSide>();
}

void MailBoxServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	AMFArrayValue args;

	args.Insert("state", "Mail");

	GameMessages::UIMessageServerToSingleClient uiMessage;
	uiMessage.target = user->GetObjectID();
	uiMessage.strMessageName = "pushGameState";
	uiMessage.args = std::move(args);
	uiMessage.SendToClient(user->GetSystemAddress());

	// The mailbox's client script marks itself in use (hides the interact icon, refuses another use) until CloseMail
	GameMessages::NotifyClientObject(self->GetObjectID(), u"OpenMail").Send(user->GetSystemAddress());
}

void MailBoxServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "toggleMail") {
		AMFArrayValue args;
		args.Insert("visible", false);
		GameMessages::UIMessageServerToSingleClient uiMessage;
		uiMessage.target = sender->GetObjectID();
		uiMessage.strMessageName = "ToggleMail";
		uiMessage.args = std::move(args);
		uiMessage.SendToClient(sender->GetSystemAddress());

		GameMessages::NotifyClientObject(self->GetObjectID(), u"CloseMail").Send(sender->GetSystemAddress());
	}
}

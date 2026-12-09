#include "PropertyBankInteract.h"
#include "GeneralUtils.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "Amf3.h"
#include "Entity.h"

void PropertyBankInteract::OnStartup(Entity* self) {
	auto* zoneControl = Game::entityManager->GetZoneControlEntity();
	if (zoneControl != nullptr) {
		zoneControl->OnFireEventServerSide(self, "CheckForPropertyOwner");
	}
}

void PropertyBankInteract::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&PropertyBankInteract::OnPlayerLoaded>();
	registrar.Register<&PropertyBankInteract::OnUse>();
	registrar.Register<&PropertyBankInteract::OnFireEventServerSide>();
}

void PropertyBankInteract::OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event) {
	[[maybe_unused]] Entity* player = event.sender;
	auto* zoneControl = Game::entityManager->GetZoneControlEntity();
	if (zoneControl != nullptr) {
		zoneControl->OnFireEventServerSide(self, "CheckForPropertyOwner");
	}
}

void PropertyBankInteract::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;

	AMFArrayValue args;

	args.Insert("state", "bank");

	GameMessages::UIMessageServerToSingleClient uiMessage;
	uiMessage.target = user->GetObjectID();
	uiMessage.strMessageName = "pushGameState";
	uiMessage.args = std::move(args);
	uiMessage.SendToClient(user->GetSystemAddress());

	GameMessages::NotifyClientObject(self->GetObjectID(), u"OpenBank", 0, 0, LWOOBJID_EMPTY, "").Send(user->GetSystemAddress());
}

void PropertyBankInteract::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "ToggleBank") {
		AMFArrayValue amfArgs;

		amfArgs.Insert("visible", false);

		GameMessages::UIMessageServerToSingleClient uiMessage;
		uiMessage.target = sender->GetObjectID();
		uiMessage.strMessageName = "ToggleBank";
		uiMessage.args = std::move(amfArgs);
		uiMessage.SendToClient(sender->GetSystemAddress());

		GameMessages::NotifyClientObject(self->GetObjectID(), u"CloseBank", 0, 0, LWOOBJID_EMPTY, "").Send(sender->GetSystemAddress());
	}
}

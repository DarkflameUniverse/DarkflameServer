#include "ZoneFireTempleServer.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Amf3.h"

void ZoneFireTempleServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&ZoneFireTempleServer::OnZoneLoadedInfo>();
	registrar.Register<&ZoneFireTempleServer::OnPlayerLoaded>();
	registrar.Register<&ZoneFireTempleServer::OnMessageBoxResponse>();
}

void ZoneFireTempleServer::OnZoneLoadedInfo(Entity* self, GameMessages::ZoneLoadedInfo& msg) {
	[[maybe_unused]] const GameMessages::ZoneLoadedInfo& info = msg;
	self->SetVar<int32_t>(u"initialPlayerCount", info.maxPlayersSoft);
}

void ZoneFireTempleServer::ToggleActivityCloseButton(Entity* player, const bool show) {
	AMFArrayValue args;
	args.Insert("bShow", show);
	GameMessages::UIMessageServerToSingleClient uiMessage;
	uiMessage.target = player->GetObjectID();
	uiMessage.strMessageName = "ToggleActivityCloseButton";
	uiMessage.args = std::move(args);
	uiMessage.SendToClient(player->GetSystemAddress());
}

// (The Lua also keeps a list of the players in the zone, which nothing reads.)
void ZoneFireTempleServer::OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event) {
	[[maybe_unused]] Entity* player = event.sender;
	ToggleActivityCloseButton(player, true);
}

void ZoneFireTempleServer::OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	[[maybe_unused]] const std::u16string& userData = event.msg.userData;
	if (!sender) return;
	const auto asked = u"|" + GeneralUtils::ASCIIToUTF16(std::to_string(sender->GetObjectID()));
	if (identifier == u"ActivityButton" && !self->GetVar<bool>(asked)) {
		self->SetVar<bool>(asked, true);
		GameMessages::DisplayMessageBox messageBox;
		messageBox.target = sender->GetObjectID();
		messageBox.bShow = true;
		messageBox.imageID = 1;
		messageBox.callbackClient = self->GetObjectID();
		messageBox.text = u"UI_EULA_CONFIRM_EXIT_LINE2";
		messageBox.identifier = u"Exit";
		messageBox.SendToClient(sender->GetSystemAddress());
	} else if (identifier == u"Exit") {
		self->SetVar<bool>(asked, false);
		if (button == 1) {
			ToggleActivityCloseButton(sender, false);
			auto* const character = sender->GetCharacter();
			auto* const characterComponent = sender->GetComponent<CharacterComponent>();
			if (character && characterComponent) characterComponent->SendToZone(character->GetLastNonInstanceZoneID());
		}
	}
}

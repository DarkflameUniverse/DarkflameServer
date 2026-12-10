#include "NsLupTeleport.h"
#include "GeneralUtils.h"
#include "dZoneManager.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "Amf3.h"

void NsLupTeleport::OnStartup(Entity* self) {
	self->SetVar(u"currentZone", static_cast<int32_t>(Game::zoneManager->GetZoneID().GetMapID()));
	self->SetVar(u"choiceZone", m_ChoiceZoneID);
	self->SetVar(u"teleportAnim", m_TeleportAnim);
	self->SetVar(u"teleportString", m_TeleportString);
	self->SetVar(u"spawnPoint", m_SpawnPoint);
}

void NsLupTeleport::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NsLupTeleport::OnUse>();
	registrar.Register<&NsLupTeleport::OnMessageBoxResponse>();
	registrar.Register<&NsLupTeleport::OnChoiceBoxResponse>();
	registrar.Register<&NsLupTeleport::OnTimerDone>();
	registrar.Register<&NsLupTeleport::OnFireEventServerSide>();
}

void NsLupTeleport::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* player = user;

	if (CheckChoice(self, player)) {
		GameMessages::UIMessageServerToSingleClient uiMessage;
		uiMessage.target = player->GetObjectID();
		uiMessage.strMessageName = "QueueChoiceBox";
		FillChoiceBoxArgs(*self, uiMessage.args);
		uiMessage.SendToClient(player->GetSystemAddress());
	} else {
		BaseOnUse(self, player);
	}
}

void NsLupTeleport::OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	[[maybe_unused]] const std::u16string& userData = event.msg.userData;
	BaseOnMessageBoxResponse(self, sender, button, identifier, userData);
}

void NsLupTeleport::OnChoiceBoxResponse(Entity* self, GameMessages::ChoiceBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& buttonIdentifier = event.msg.buttonIdentifier;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	BaseChoiceBoxRespond(self, sender, button, buttonIdentifier, identifier);
}

void NsLupTeleport::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	BaseOnTimerDone(self, timerName);
}

void NsLupTeleport::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	BaseOnFireEventServerSide(self, sender, args, param1, param2, param3);
}

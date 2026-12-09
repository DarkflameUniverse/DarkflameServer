#include "NsLegoClubDoor.h"
#include "GeneralUtils.h"
#include "dZoneManager.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "Amf3.h"

void NsLegoClubDoor::OnStartup(Entity* self) {
	self->SetVar(u"currentZone", static_cast<int32_t>(Game::zoneManager->GetZoneID().GetMapID()));
	self->SetVar(u"choiceZone", m_ChoiceZoneID);
	self->SetVar(u"teleportAnim", m_TeleportAnim);
	self->SetVar(u"teleportString", m_TeleportString);
	self->SetVar(u"spawnPoint", m_SpawnPoint);

	teleportArgs.Reset();

	teleportArgs.Insert("callbackClient", std::to_string(self->GetObjectID()));
	teleportArgs.Insert("strIdentifier", "choiceDoor");
	teleportArgs.Insert("title", "%[UI_CHOICE_DESTINATION]");

	auto& choiceOptions = *teleportArgs.InsertArray("options");

	{
		auto& nsArgs = *choiceOptions.PushArray();

		nsArgs.Insert("image", "textures/ui/zone_thumnails/Nimbus_Station.dds");
		nsArgs.Insert("caption", "%[UI_CHOICE_NS]");
		nsArgs.Insert("identifier", "zoneID_1200");
		nsArgs.Insert("tooltipText", "%[UI_CHOICE_NS_HOVER]");
	}

	{
		auto& ntArgs = *choiceOptions.PushArray();

		ntArgs.Insert("image", "textures/ui/zone_thumnails/Nexus_Tower.dds");
		ntArgs.Insert("caption", "%[UI_CHOICE_NT]");
		ntArgs.Insert("identifier", "zoneID_1900");
		ntArgs.Insert("tooltipText", "%[UI_CHOICE_NT_HOVER]");
	}
}

void NsLegoClubDoor::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NsLegoClubDoor::OnUse>();
	registrar.Register<&NsLegoClubDoor::OnMessageBoxResponse>();
	registrar.Register<&NsLegoClubDoor::OnChoiceBoxResponse>();
	registrar.Register<&NsLegoClubDoor::OnTimerDone>();
	registrar.Register<&NsLegoClubDoor::OnFireEventServerSide>();
}

void NsLegoClubDoor::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* player = user;

	if (CheckChoice(self, player)) {
		GameMessages::UIMessageServerToSingleClient uiMessage;
		uiMessage.target = player->GetObjectID();
		uiMessage.strMessageName = "QueueChoiceBox";
		uiMessage.args = std::move(teleportArgs);
		uiMessage.SendToClient(player->GetSystemAddress());
	} else if (self->GetVar<int32_t>(u"currentZone") != m_ChoiceZoneID) {
		AMFArrayValue multiArgs;
		multiArgs.Insert("state", "Lobby");

		AMFArrayValue* context = multiArgs.InsertArray("context");
		context->Insert("user", std::to_string(player->GetObjectID()));
		context->Insert("callbackObj", std::to_string(self->GetObjectID()));
		context->Insert("HelpVisible", "show");
		context->Insert("type", "Lego_Club_Valid");

		GameMessages::UIMessageServerToSingleClient uiMessage;
		uiMessage.target = player->GetObjectID();
		uiMessage.strMessageName = "pushGameState";
		uiMessage.args = std::move(multiArgs);
		uiMessage.SendToClient(player->GetSystemAddress());
	} else {
		BaseOnUse(self, player);
	}
}

void NsLegoClubDoor::OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	[[maybe_unused]] const std::u16string& userData = event.msg.userData;
	std::u16string strIdentifier = identifier;

	if (strIdentifier == u"PlayButton" || strIdentifier == u"CloseButton") {
		strIdentifier = u"TransferBox";
	}

	BaseOnMessageBoxResponse(self, sender, button, strIdentifier, userData);
}

void NsLegoClubDoor::OnChoiceBoxResponse(Entity* self, GameMessages::ChoiceBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& buttonIdentifier = event.msg.buttonIdentifier;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	BaseChoiceBoxRespond(self, sender, button, buttonIdentifier, identifier);
}

void NsLegoClubDoor::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	BaseOnTimerDone(self, timerName);
}

void NsLegoClubDoor::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	BaseOnFireEventServerSide(self, sender, args, param1, param2, param3);
}

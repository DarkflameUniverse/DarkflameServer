#include "AmConsoleTeleportServer.h"
#include "GeneralUtils.h"
#include "ChooseYourDestinationNsToNt.h"
#include "Amf3.h"

void AmConsoleTeleportServer::OnStartup(Entity* self) {
	self->SetVar(u"teleportAnim", m_TeleportAnim);
	self->SetVar(u"teleportString", m_TeleportString);
	self->SetVar(u"teleportEffectID", m_TeleportEffectID);
	self->SetVar(u"teleportEffectTypes", m_TeleportEffectTypes);
}

void AmConsoleTeleportServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AmConsoleTeleportServer::OnUse>();
	registrar.Register<&AmConsoleTeleportServer::OnMessageBoxResponse>();
	registrar.Register<&AmConsoleTeleportServer::OnChoiceBoxResponse>();
	registrar.Register<&AmConsoleTeleportServer::OnTimerDone>();
	registrar.Register<&AmConsoleTeleportServer::OnFireEventServerSide>();
}

void AmConsoleTeleportServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	BaseOnUse(self, user);
}

void AmConsoleTeleportServer::OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	[[maybe_unused]] const std::u16string& userData = event.msg.userData;
	BaseOnMessageBoxResponse(self, sender, button, identifier, userData);
}

void AmConsoleTeleportServer::OnChoiceBoxResponse(Entity* self, GameMessages::ChoiceBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& buttonIdentifier = event.msg.buttonIdentifier;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;

}

void AmConsoleTeleportServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	BaseOnTimerDone(self, timerName);
}

void AmConsoleTeleportServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	BaseOnFireEventServerSide(self, sender, args, param1, param2, param3);
}

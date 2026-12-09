#include "NtConsoleTeleportServer.h"
#include "GeneralUtils.h"
#include "Entity.h"
#include "Amf3.h"

void NtConsoleTeleportServer::OnStartup(Entity* self) {
	self->SetVar(u"teleportAnim", m_TeleportAnim);
	self->SetVar(u"teleportString", m_TeleportString);
}

void NtConsoleTeleportServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtConsoleTeleportServer::OnUse>();
	registrar.Register<&NtConsoleTeleportServer::OnMessageBoxResponse>();
	registrar.Register<&NtConsoleTeleportServer::OnChoiceBoxResponse>();
	registrar.Register<&NtConsoleTeleportServer::OnTimerDone>();
	registrar.Register<&NtConsoleTeleportServer::OnFireEventServerSide>();
}

void NtConsoleTeleportServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	BaseOnUse(self, user);
}

void NtConsoleTeleportServer::OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	[[maybe_unused]] const std::u16string& userData = event.msg.userData;
	BaseOnMessageBoxResponse(self, sender, button, identifier, userData);
}

void NtConsoleTeleportServer::OnChoiceBoxResponse(Entity* self, GameMessages::ChoiceBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& buttonIdentifier = event.msg.buttonIdentifier;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;

}

void NtConsoleTeleportServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	BaseOnTimerDone(self, timerName);
}

void NtConsoleTeleportServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	BaseOnFireEventServerSide(self, sender, args, param1, param2, param3);
}

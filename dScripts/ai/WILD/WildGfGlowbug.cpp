#include "WildGfGlowbug.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

void WildGfGlowbug::OnStartup(Entity* self){
	self->SetVar(u"switch", false);
}

void WildGfGlowbug::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&WildGfGlowbug::OnFireEventServerSide>();
	registrar.Register<&WildGfGlowbug::OnUse>();
}

void WildGfGlowbug::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "physicsReady") {
		auto switchState = self->GetVar<bool>(u"switch");
		if (!switchState) {
			GameMessages::StopFXEffect(self->GetObjectID(), true, "glowlight").Send(UNASSIGNED_SYSTEM_ADDRESS);
		} else if (switchState) {
			GameMessages::PlayFXEffect(self->GetObjectID(), -1, u"light", "glowlight").Send(UNASSIGNED_SYSTEM_ADDRESS);
		}
	}
}

void WildGfGlowbug::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto switchState = self->GetVar<bool>(u"switch");
	if (switchState) {
		GameMessages::StopFXEffect(self->GetObjectID(), true, "glowlight").Send(UNASSIGNED_SYSTEM_ADDRESS);
		self->SetVar(u"switch", false);
	} else if (!switchState) {
		GameMessages::PlayFXEffect(self->GetObjectID(), -1, u"light", "glowlight").Send(UNASSIGNED_SYSTEM_ADDRESS);
		self->SetVar(u"switch", true);
	}
}

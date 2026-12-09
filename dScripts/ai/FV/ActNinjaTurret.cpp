#include "ActNinjaTurret.h"
#include "GeneralUtils.h"
#include "eQuickBuildState.h"

void ActNinjaTurret::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&ActNinjaTurret::OnQuickBuildNotifyState>();
	registrar.Register<&ActNinjaTurret::OnFireEventServerSide>();
}

void ActNinjaTurret::OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event) {
	[[maybe_unused]] eQuickBuildState state = event.msg.state;
	if (state == eQuickBuildState::COMPLETED) {
		self->SetVar(u"AmBuilt", true);
	} else if (state == eQuickBuildState::RESETTING) {
		self->SetVar(u"AmBuilt", false);
	}
}

void
ActNinjaTurret::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "ISpawned" && self->GetVar<bool>(u"AmBuilt")) {
		sender->Smash();
	}
}

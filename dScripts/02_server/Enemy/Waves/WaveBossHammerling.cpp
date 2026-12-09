#include "WaveBossHammerling.h"
#include "GeneralUtils.h"
#include "BaseCombatAIComponent.h"
#include "Entity.h"

void WaveBossHammerling::OnStartup(Entity* self) {
	BaseWavesGenericEnemy::OnStartup(self);

	auto* combatAIComponent = self->GetComponent<BaseCombatAIComponent>();
	if (combatAIComponent != nullptr) {
		combatAIComponent->SetDisabled(true);
		combatAIComponent->SetStunImmune(true);
	}

	self->AddToGroup("boss");
}

void WaveBossHammerling::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	BaseWavesGenericEnemy::RegisterMessages(registrar);
	registrar.Register<&WaveBossHammerling::OnFireEventServerSide>();
}

void WaveBossHammerling::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "startAI") {
		auto* combatAIComponent = self->GetComponent<BaseCombatAIComponent>();
		if (combatAIComponent != nullptr) {
			combatAIComponent->SetDisabled(false);
		}
	}
}

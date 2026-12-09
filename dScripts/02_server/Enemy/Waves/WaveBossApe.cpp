#include "WaveBossApe.h"
#include "GeneralUtils.h"
#include "BaseCombatAIComponent.h"
#include "Entity.h"

void WaveBossApe::OnStartup(Entity* self) {
	BaseWavesGenericEnemy::OnStartup(self);

	self->SetVar<LOT>(u"QuickbuildAnchorLOT", 12900);
	self->SetVar<uint32_t>(u"GroundPoundSkill", 725);
	self->SetVar<float_t>(u"reviveTime", 12);
	self->SetVar<float_t>(u"AnchorDamageDelayTime", 0.5f);
	self->SetVar<float_t>(u"spawnQBTime", 5.0f);

	auto* combatAIComponent = self->GetComponent<BaseCombatAIComponent>();
	if (combatAIComponent != nullptr) {
		combatAIComponent->SetDisabled(true);
		combatAIComponent->SetStunImmune(true);
	}

	self->AddToGroup("boss");

	BaseEnemyApe::OnStartup(self);
}

void WaveBossApe::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	BaseEnemyApe::RegisterMessages(registrar);
	BaseWavesGenericEnemy::RegisterMessages(registrar);
	registrar.Register<&WaveBossApe::OnDie>();
	registrar.Register<&WaveBossApe::OnFireEventServerSide>();
}

void WaveBossApe::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	BaseWavesGenericEnemy::OnDie(self, event);
	BaseEnemyApe::OnDie(self, event);
}

void WaveBossApe::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "startAI") {
		auto* combatAIComponent = self->GetComponent<BaseCombatAIComponent>();
		if (combatAIComponent != nullptr) {
			combatAIComponent->SetDisabled(false);
			combatAIComponent->SetStunImmune(false);
		}
	} else {
		BaseEnemyApe::OnFireEventServerSide(self, event);
	}
}

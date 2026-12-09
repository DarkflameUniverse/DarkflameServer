#include "LupGenericInteract.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

const LuaAI::Settings& LupGenericInteract::Settings() {
	static const LuaAI::Settings settings = [] {
		LuaAI::Settings set{};
		set.aggroRadius = 20.0f;
		set.tetherRadius = 30.0f;
		set.tetherSpeed = 0.75f;
		set.wanderRadius = 10;
		set.aggression = LuaAI::Aggression::Passive;
		set.aggroDist = 5.0f;
		set.aggroSpeed = 1.0f;
		set.aggroEmote = false;
		set.aggroEmoteDelay = 1.0f;
		set.movementType = LuaAI::MovementType::Wander;
		set.wanderChance = 100;
		set.wanderDelayMin = 5;
		set.wanderDelayMax = 15;
		set.wanderSpeed = 0.5f;
		set.wanderEmote = false;
		set.wanderEmoteWeight = 30;
		set.wanderEmoteType1 = u"salute";
		return set;
	}();
	return settings;
}

// onStartup: loadOnce, getVarables, CreateStates, oStart
void LupGenericInteract::OnStartup(Entity* self) {
	StartLuaAI(self, Settings());
}

void LupGenericInteract::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	LuaAIScript::RegisterMessages(registrar);
	registrar.Register<&LupGenericInteract::OnUse>();
}

void LupGenericInteract::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	GameMessages::PlayAnimation(self->GetObjectID(), u"interact").Send(UNASSIGNED_SYSTEM_ADDRESS);
}

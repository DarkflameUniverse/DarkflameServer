#include "AgSentinelGuard.h"

const LuaAI::Settings& AgSentinelGuard::Settings() {
	static const LuaAI::Settings settings = [] {
		LuaAI::Settings set{};
		set.suspendLuaAI = true;
		set.aggroRadius = 20.0f;
		set.tetherRadius = 80.0f;
		set.tetherSpeed = 0.0f;
		set.wanderRadius = 0;
		set.aggression = LuaAI::Aggression::Aggressive;
		set.aggroDist = 7.0f;
		set.aggroSpeed = 0.0f;
		set.aggroEmote = false;
		set.aggroEmoteDelay = 1.0f;
		set.movementType = LuaAI::MovementType::Guard;
		set.wanderChance = 0;
		set.wanderDelayMin = 5;
		set.wanderDelayMax = 5;
		set.wanderSpeed = 0.0f;
		set.wanderEmote = false;
		set.wanderEmoteWeight = 30;
		set.wanderEmoteType1 = u"salute";
		return set;
	}();
	return settings;
}

// onStartup: loadOnce, getVarables, CreateStates, oStart
void AgSentinelGuard::OnStartup(Entity* self) {
	StartLuaAI(self, Settings());
}

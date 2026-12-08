#include "WblRcIntroRobotanist.h"

const LuaAI::Settings& WblRcIntroRobotanist::Settings() {
	static const LuaAI::Settings settings = [] {
		LuaAI::Settings set{};
		set.aggroRadius = 30.0f;
		set.tetherRadius = 80.0f;
		set.tetherSpeed = 8.0f;
		set.wanderRadius = 8;
		set.aggression = LuaAI::Aggression::Neutral;
		set.aggroDist = 3.0f;
		set.aggroSpeed = 2.0f;
		set.aggroEmote = false;
		set.aggroEmoteDelay = 1.0f;
		set.movementType = LuaAI::MovementType::Wander;
		set.wanderChance = 100;
		set.wanderDelayMin = 5;
		set.wanderDelayMax = 5;
		set.wanderSpeed = 0.5f;
		set.wanderEmote = false;
		set.wanderEmoteWeight = 30;
		set.wanderEmoteType1 = u"salute";
		return set;
	}();
	return settings;
}

// onStartup: loadOnce, getVarables, CreateStates, oStart
void WblRcIntroRobotanist::OnStartup(Entity* self) {
	StartLuaAI(self, Settings());
}

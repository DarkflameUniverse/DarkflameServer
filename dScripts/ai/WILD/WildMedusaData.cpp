#include "WildMedusaData.h"

#include "Entity.h"

const MedusaSnakes::Part* MedusaSnakes::GetPart(const LOT lot) {
	for (const auto& part : PARTS) {
		if (part.lot == lot) return &part;
	}
	return nullptr;
}

const LuaAI::Settings& MedusaSnakes::MedusaAi() {
	static const LuaAI::Settings settings = [] {
		LuaAI::Settings set{};
		set.aggroRadius = 15.0f;
		set.tetherRadius = 50.0f;
		set.tetherSpeed = 1.0f;
		set.wanderRadius = 25;
		set.aggression = LuaAI::Aggression::Aggressive;
		set.aggroDist = 8.0f;
		set.aggroSpeed = 1.0f;
		set.aggroEmote = false;
		set.aggroEmoteDelay = 1.0f;
		set.movementType = LuaAI::MovementType::Wander;
		set.wanderChance = 100;
		set.wanderDelayMin = 1;
		set.wanderDelayMax = 10;
		set.wanderSpeed = 0.65f;
		set.wanderEmote = false;
		set.wanderEmoteWeight = 30;
		set.wanderEmoteType1 = u"salute";
		// Its Set['SuspendLuaAI'] = true is wiped by the Set = {} after it
		return set;
	}();
	return settings;
}

// The same for all five parts
const LuaAI::Settings& MedusaSnakes::SnakeAi() {
	static const LuaAI::Settings settings = [] {
		LuaAI::Settings set{};
		set.aggroRadius = 50.0f;
		set.tetherRadius = 50.0f;
		set.tetherSpeed = 8.0f;
		set.wanderRadius = 8;
		set.aggression = LuaAI::Aggression::Passive;
		set.aggroDist = 7.0f;
		set.aggroSpeed = 3.5f;
		set.movementType = LuaAI::MovementType::Guard;
		set.wanderChance = 0;
		set.wanderDelayMin = 9999;
		set.wanderDelayMax = 9999;
		set.wanderSpeed = 0.5f;
		set.wanderEmote = false;
		set.wanderEmoteWeight = 30;
		set.wanderEmoteType1 = u"salute";
		return set;
	}();
	return settings;
}

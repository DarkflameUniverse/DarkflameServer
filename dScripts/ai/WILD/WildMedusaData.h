#pragma once

// The Medusa (L_WILD_MEDUSA.lua) and its five snake parts (L_WILD_snake_01..05.lua): the parts it spawns, the
// chain of notifications that turns each one hostile when the one before it dies, and the Set tables they run the
// shared Lua AI with.

#include "dCommonVars.h"
#include "NiPoint3.h"
#include "LuaAIMachine.h"

#include <array>
#include <string>

class Entity;

namespace MedusaSnakes {
	constexpr LOT MEDUSA_LOT = 6602;
	constexpr const char* GROUP = "snakesonaplane";
	// The Medusa turns hostile on this one, from the last part to die
	constexpr const char* MEDUSA_NOTIFY = "next5";
	constexpr const char16_t* MEDUSA_EFFECT = u"medusa";
	constexpr int32_t HOSTILE_FACTION = 4;

	// The parts' SnakeStartup and SnakeFollow timers, and part 5's SnakeGlow
	constexpr float STARTUP_TIME = 0.2f;
	constexpr float FOLLOW_TIME = 0.3f;
	constexpr float GLOW_TIME = 2.0f;
	constexpr const char16_t* GLOW_EFFECT = u"red";

	// FollowTarget { radius = 4.5, speed = 1, keepFollowing = true }
	constexpr float FOLLOW_RADIUS = 4.5f;
	constexpr float FOLLOW_SPEED = 1.0f;
	constexpr bool FOLLOW_KEEP = true;

	// OverrideFriction { bEnableOverride = true, fFriction = 10 }
	constexpr float PART_FRICTION = 10.0f;

	struct Part {
		LOT lot;
		// Where the Medusa's onStartup loads it, from the Medusa's position
		NiPoint3 offset;
		// What its onDie tells the group
		const char* notifyOnDeath;
		// What turns it hostile (none for part 5, hostile from its startup)
		const char* turnsHostileOn;
		const char16_t* hostileEffect;
		// The part it follows
		LOT follows;
	};

	// In the order the Medusa loads them; part 5 (6568) is the first one to fight
	constexpr std::array<Part, 5> PARTS{ {
		{ 6564, { 0.0f, 0.0f, 5.0f }, "next5", "next4", u"purple", MEDUSA_LOT },
		{ 6565, { 0.0f, 0.0f, -5.0f }, "next4", "next3", u"blue", 6564 },
		{ 6566, { 5.0f, 0.0f, 0.0f }, "next3", "next2", u"green", 6565 },
		{ 6567, { -5.0f, 0.0f, 0.0f }, "next2", "next1", u"yellow", 6566 },
		{ 6568, { 5.0f, 0.0f, -5.0f }, "next1", "", u"", 6567 },
	} };

	// The part with this LOT, or nullptr
	const Part* GetPart(LOT lot);

	// The scripts' Set tables, for the shared Lua AI
	const LuaAI::Settings& MedusaAi();
	const LuaAI::Settings& SnakeAi();
};

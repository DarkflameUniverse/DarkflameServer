#pragma once
#include "LuaAIScript.h"

// L_AG_SENTINEL_GUARD.lua: the Sentinel camp guards run the shared Lua AI with its fights handed to their own
// combat AI (SuspendLuaAI)
class AgSentinelGuard final : public LuaAIScript {
public:
	void OnStartup(Entity* self) override;

	// Its Set table
	static const LuaAI::Settings& Settings();
};

#pragma once
#include "LuaAIScript.h"

// L_AG_DARKLING_MECH.lua: the property darkling mech on the shared Lua AI with its fights and movement handed to its
// own combat AI; when it dies it leaves a quick build turret (L_AG_TURRET.lua) on the ground for its killer.
class AgDarklingMech final : public LuaAIScript {
public:
	void OnStartup(Entity* self) override;

	// Its Set table
	static const LuaAI::Settings& Settings();

	static constexpr LOT QUICKBUILD_TURRET_LOT = 6254;
	static constexpr int32_t FACTION = 4;

protected:
	// onTemplateDie
	void OnLuaDie(Entity* self, Entity* killer) override;
	// Its onTimerDone replaces the shared one and only handles PrepTime, a timer nothing adds (commented out in
	// the original)
	void OnLuaTimerDone(Entity* self, const std::string& timerName) override {}
};

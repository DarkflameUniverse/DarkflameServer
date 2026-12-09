#pragma once
#include "ScriptMessages.h"
#include "LuaAIScript.h"

// L_AG_TURRET.lua (forShip false) and L_AG_TURRET_FOR_SHIP.lua (forShip true): a quick build turret on the shared
// Lua AI whose combat AI only runs once it is built; it counts seconds and dies at its kill time unless someone is
// building it. The ship's turret has no Lua movement, lives longer, keeps its gravity, has no owner once built and
// is not put back when a build is cancelled.
class AgTurret final : public LuaAIScript {
public:
	explicit AgTurret(const bool forShip) : m_ForShip{ forShip } {}

	void OnStartup(Entity* self) override;
	// onRebuildNotifyState, completed: the player is the builder
	void OnQuickBuildComplete(Entity* self, Entity* target) override;
	// onRebuildNotifyState: a cancelled build goes back to incomplete (onRebuildCancel)
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event);
	void OnQuickBuildStart(Entity* self, GameMessages::RebuildStart& msg);

	// Its Set table
	static const LuaAI::Settings& Settings(bool forShip);

	static constexpr LOT QUICKBUILD_TURRET_LOT = 6254;
	static constexpr float TICK_TIME = 1.0f;
	static constexpr int32_t KILL_TIME = 20;
	static constexpr int32_t KILL_TIME_FOR_SHIP = 75;

protected:
	void OnLuaTimerDone(Entity* self, const std::string& timerName) override;

private:
	bool m_ForShip;
};

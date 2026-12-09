#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// TURRET.lua: the Assembly Engineer turret. Its combat AI is off until it is built; it can't be stunned, interrupted,
// knocked back or pulled; it dies 30 seconds after it was placed, once nobody is building it.
class Turret : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnQuickBuildStart(Entity* self, GameMessages::RebuildStart& msg);
	void OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	static void SetCombatAI(Entity* self, bool enabled);
	static constexpr int32_t KILL_TIME = 30;
};

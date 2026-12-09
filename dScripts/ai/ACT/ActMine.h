#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class ActMine : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event);
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	int MAX_WARNINGS = 3;
	float MINE_RADIUS = 10.0;
	float TICK_TIME = 0.25;
	float BLOWED_UP_TIME = 0.1;
	uint32_t SKILL_ID = 317;
	uint32_t BEHAVIOR_ID = 3719;
};


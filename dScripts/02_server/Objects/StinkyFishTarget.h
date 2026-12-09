#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class StinkyFishTarget : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	const LOT SHARK_LOT = 8570;
};

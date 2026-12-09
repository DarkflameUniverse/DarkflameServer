# pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class GfApeSmashingQB : public CppScripts::Script {
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnQuickBuildComplete(Entity* self, Entity* target) override;
};

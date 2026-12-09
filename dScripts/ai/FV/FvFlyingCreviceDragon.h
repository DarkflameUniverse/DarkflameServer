#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvFlyingCreviceDragon : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnArrived(Entity* self);
};

#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvBrickPuzzleServer : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};

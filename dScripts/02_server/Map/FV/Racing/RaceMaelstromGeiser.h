#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class RaceMaelstromGeiser : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
};

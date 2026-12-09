#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgBusDoor : public CppScripts::Script
{
public:
	void OnStartup(Entity* self);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	void MoveDoor(Entity* self, bool bOpen);
	int m_Counter;
	int m_OuterCounter;
};


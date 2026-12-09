#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class GfCaptainsCannon : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	int32_t m_SharkItemID = 7343;
};

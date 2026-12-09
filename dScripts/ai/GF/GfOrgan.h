#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class GfOrgan : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	bool m_canUse;
};

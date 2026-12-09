#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgShipPlayerShockServer : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	std::u16string shockAnim = u"knockback-recovery";
	float fxTime = 2.0;
	bool active = false;
};


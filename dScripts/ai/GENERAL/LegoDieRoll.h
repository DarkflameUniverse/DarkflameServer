#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class LegoDieRoll : public CppScripts::Script {
public:
	void OnStartup(Entity* self);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	constexpr static const float animTime = 2.0f;
};


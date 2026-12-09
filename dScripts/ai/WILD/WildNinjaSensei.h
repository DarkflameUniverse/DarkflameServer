#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class WildNinjaSensei : public CppScripts::Script {
public:
	void OnStartup(Entity* self);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};


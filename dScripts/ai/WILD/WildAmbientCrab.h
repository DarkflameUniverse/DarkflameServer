#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class WildAmbientCrab final : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

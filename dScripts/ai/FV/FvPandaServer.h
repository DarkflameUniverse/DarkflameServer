#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvPandaServer : public CppScripts::Script {
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnNotifyPetTamingMinigame(Entity* self, GameMessages::NotifyPetTamingMinigameEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};

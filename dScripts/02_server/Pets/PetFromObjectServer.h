#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class PetFromObjectServer : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnNotifyPetTamingMinigame(Entity* self, GameMessages::NotifyPetTamingMinigameEvent& event);
};

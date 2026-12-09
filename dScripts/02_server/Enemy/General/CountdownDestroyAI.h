#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

#include "GameMessages.h"

class CountdownDestroyAI : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void CountdownStartup(Entity& self);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnHit(Entity* self, GameMessages::OnHit& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	bool OnNotifyCombatAIStateChange(Entity& self, GameMessages::NotifyCombatAIStateChange& msg);
};

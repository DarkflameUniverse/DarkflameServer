#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AmDropshipComputer : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnDie(Entity* self, GameMessages::DieEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	const LOT m_NexusTalonDataCard = 12323;
};

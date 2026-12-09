#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvMaelstromDragon : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
	void OnHitOrHealResult(Entity* self, GameMessages::HitOrHealResult& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};

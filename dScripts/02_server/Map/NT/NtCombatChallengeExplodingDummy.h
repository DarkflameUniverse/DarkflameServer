#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NtCombatChallengeExplodingDummy : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
	void OnHitOrHealResult(Entity* self, GameMessages::HitOrHealResult& msg);
};

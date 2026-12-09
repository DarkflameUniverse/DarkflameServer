#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AmShieldGeneratorQuickbuild : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnDie(Entity* self, GameMessages::DieEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnQuickBuildComplete(Entity* self, Entity* target) override;

	void StartShield(Entity* self);
	void BuffPlayers(Entity* self);
	void EnemyEnteredShield(Entity* self, Entity* intruder);
};

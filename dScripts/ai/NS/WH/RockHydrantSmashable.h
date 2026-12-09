#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class RockHydrantSmashable : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
private:
	LOT ROCK_HYDRANT_BROKEN = 12293;
};


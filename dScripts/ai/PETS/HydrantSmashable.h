#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class HydrantSmashable : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
private:
	LOT HYDRANT_BROKEN = 7328;
};

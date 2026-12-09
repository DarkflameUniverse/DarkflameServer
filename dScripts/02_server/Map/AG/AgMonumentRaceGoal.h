#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgMonumentRaceGoal : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
};

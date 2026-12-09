#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class TouchMissionUpdateServer : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
};


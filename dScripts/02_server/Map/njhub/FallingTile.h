#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FallingTile : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
	void OnWaypointReached(Entity* self, uint32_t waypointIndex) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};

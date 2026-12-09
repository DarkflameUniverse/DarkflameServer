#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AmSkullkinTower : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;

	void SpawnLegs(Entity* self, const std::string& loc);

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;

	void OnChildLoaded(Entity& self, GameMessages::ChildLoaded& msg);

	void NotifyDie(Entity* self, Entity* other, Entity* killer);

	void HandleChildRemoved(Entity* self, Entity* child);

	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);

	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};

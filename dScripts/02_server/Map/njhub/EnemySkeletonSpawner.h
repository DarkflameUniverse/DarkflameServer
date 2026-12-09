#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class EnemySkeletonSpawner final : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnHit(Entity* self, GameMessages::OnHit& msg);
	void StartHatching(Entity* self);
};


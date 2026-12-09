#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgQbElevator : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void OnQuickBuildComplete(Entity* self, Entity* target) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

private:
	void killTimerStartup(Entity* self) const;

	// constants
	float endTime = 4.0f;
	float startTime = 8.0f;
	float killTime = 10.0f;
	float proxRadius = 5.0f;
};

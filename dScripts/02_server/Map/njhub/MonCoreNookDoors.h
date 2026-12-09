#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class MonCoreNookDoors : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;

	void SpawnDoor(Entity* self);

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;

	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);

	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};


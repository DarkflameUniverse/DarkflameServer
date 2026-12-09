#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class QbSpawner : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnChildLoaded(Entity& self, GameMessages::ChildLoaded& msg);
	void HandleChildRemoved(Entity* self, Entity* child);
	void AggroTargetObject(Entity* self, Entity* enemy);
private:
	const int m_DefaultMobNum = 3;
	const float m_DefaultSpawnDist = 25.0;
	const LWOOBJID m_DefaultMobTemplate = 4712;
	const float m_DefaultSpawnTime = 2.0;
};

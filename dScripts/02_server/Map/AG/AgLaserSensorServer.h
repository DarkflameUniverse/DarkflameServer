#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class SkillComponent;

class AgLaserSensorServer : public CppScripts::Script {
public:
	void OnStartup(Entity* self);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
private:
	float m_RepelForce = -25.0f;
	int m_SkillCastID = 163;
};


#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class VanityObject;
class DLUVanityTeleportingObject : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

private:
	VanityObject* m_Object;
	float m_TeleportInterval = 15.0f;
};

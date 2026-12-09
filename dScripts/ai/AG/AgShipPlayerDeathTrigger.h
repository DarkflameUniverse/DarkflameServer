#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgShipPlayerDeathTrigger : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
};


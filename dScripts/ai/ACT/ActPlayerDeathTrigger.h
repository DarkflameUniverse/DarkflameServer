#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class ActPlayerDeathTrigger : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
};


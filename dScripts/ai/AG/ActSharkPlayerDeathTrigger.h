#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class ActSharkPlayerDeathTrigger : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};


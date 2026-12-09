#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class Lieutenant : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;

	void OnDie(Entity* self, GameMessages::DieEvent& event);
};


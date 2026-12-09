#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvMaelstromCavalry : public CppScripts::Script
{
public:
	void OnStartup(Entity* self);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
};

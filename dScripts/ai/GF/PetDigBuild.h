#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class PetDigBuild : public CppScripts::Script
{
public:
	void OnQuickBuildComplete(Entity* self, Entity* target);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
};

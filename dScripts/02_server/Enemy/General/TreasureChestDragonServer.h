#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class TreasureChestDragonServer : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

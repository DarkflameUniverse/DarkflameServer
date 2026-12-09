#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvConsoleRightQuickbuild : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event);
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

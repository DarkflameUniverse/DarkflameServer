#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgCagedBricksServer : public CppScripts::Script {
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

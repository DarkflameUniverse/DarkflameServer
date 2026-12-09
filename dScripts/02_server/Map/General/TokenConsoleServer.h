#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class TokenConsoleServer : public CppScripts::Script {
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);

private:
	int bricksToTake = 25;
	int tokensToGive = 5;
};

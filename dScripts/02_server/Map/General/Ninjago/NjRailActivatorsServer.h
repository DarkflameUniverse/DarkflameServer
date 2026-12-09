#pragma once
#include "ScriptMessages.h"
#include "NjRailPostServer.h"

class NjRailActivatorsServer : public NjRailPostServer {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

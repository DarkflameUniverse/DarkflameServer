#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvDragonInstanceServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event);
};

#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class BootyDigServer : public CppScripts::Script {
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};

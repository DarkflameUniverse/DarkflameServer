#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class PropertyBankInteract : public CppScripts::Script {
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event);
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};

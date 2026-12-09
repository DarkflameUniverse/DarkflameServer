#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class WildGfGlowbug : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

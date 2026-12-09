#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class WildNinjaStudent : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);
};


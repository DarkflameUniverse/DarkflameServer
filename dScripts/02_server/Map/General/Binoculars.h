#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class Binoculars : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

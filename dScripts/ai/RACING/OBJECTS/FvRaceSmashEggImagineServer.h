#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvRaceSmashEggImagineServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
};

#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvNinjaGuard final : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnEmoteReceived(Entity* self, GameMessages::EmoteReceived& msg);

};

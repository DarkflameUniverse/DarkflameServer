#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgSalutingNpcs final : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnEmoteReceived(Entity* self, GameMessages::EmoteReceived& msg);
};

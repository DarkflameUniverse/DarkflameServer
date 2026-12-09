#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class ActNinjaTurret : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};


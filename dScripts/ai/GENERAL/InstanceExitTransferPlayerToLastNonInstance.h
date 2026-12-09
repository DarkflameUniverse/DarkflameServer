#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class InstanceExitTransferPlayerToLastNonInstance : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event);
};

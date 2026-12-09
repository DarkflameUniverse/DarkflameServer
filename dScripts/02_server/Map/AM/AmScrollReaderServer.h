#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AmScrollReaderServer : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event);
};

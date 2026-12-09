#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class VeMissionConsole : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
private:
	const std::u16string m_NumberVariable = u"num";
};

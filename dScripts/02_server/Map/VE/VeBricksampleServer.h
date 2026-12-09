#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class VeBricksampleServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	const std::u16string m_LootVariable = u"Loot";
};

#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AmTeapotServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
private:
	LOT BLUE_FLOWER_LEAVES = 12317;
	LOT WU_S_IMAGINATION_TEA = 12109;
};

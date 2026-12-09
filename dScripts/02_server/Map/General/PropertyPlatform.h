#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class PropertyPlatform : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnQuickBuildComplete(Entity* self, Entity* target) override;
private:
	float_t movementDelay = 10.0f;
	float_t effectDelay = 5.0f;
	float_t dieDelay = 5.0f;
	uint32_t desiredWaypoint = 1;
};

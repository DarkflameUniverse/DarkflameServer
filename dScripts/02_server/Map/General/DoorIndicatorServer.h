#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// L_DOOR_INDICATOR_SERVER.lua (Fire Temple): the event named by name_activated_event or name_deactivated_event lights
// the indicator's flame (FlameOn). The Lua sets it true for both.
class DoorIndicatorServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};

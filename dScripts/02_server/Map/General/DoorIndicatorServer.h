#pragma once
#include "CppScripts.h"

// L_DOOR_INDICATOR_SERVER.lua (Fire Temple): the event named by name_activated_event or name_deactivated_event lights
// the indicator's flame (FlameOn). The Lua sets it true for both.
class DoorIndicatorServer : public CppScripts::Script {
public:
	void OnFireEventServerSide(Entity* self, Entity* sender, std::string args, int32_t param1, int32_t param2, int32_t param3) override;
};

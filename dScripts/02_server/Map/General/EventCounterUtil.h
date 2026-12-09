#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// L_EVENT_COUNTER_UTIL.lua: a counter worked by events its config names (increment / decrement), from min (0) to max
// (1). Reaching max fires maxHit_event at maxHit_group; back at min it fires minHit_event at minHit_group.
class EventCounterUtil : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};

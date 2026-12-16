#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

/**
 * L_NP_DIRTDROP_OBJECT.lua: the construction dirt drop (LOTs 3803 and 3804, in Portabello). On the "dirtDrop" event
 * (at most once in 5 seconds) the sender plays "press", the object dies if it can be smashed, and a second later
 * everything within 8 stops: its timers are cancelled, it stops pathing, takes off its first item and plays
 * "dirtDrop". Nothing starts it again: the "Continue" timer it is given is handled by none of their scripts.
 */
class NpDirtDropObject : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
};

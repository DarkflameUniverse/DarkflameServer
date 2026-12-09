#pragma once

// The base for a script whose original requires the shared Lua AI (State, o_StateCreate, o_mis, o_Main) and runs
// loadOnce, getVarables, CreateStates and oStart: call StartLuaAI from OnStartup with its Set table. It handles the
// messages o_onEvent and the states do; a script with its own onTimerDone or onDie in the original overrides
// OnLuaTimerDone or OnLuaDie (the states still get theirs first), one with its own onNotifyObject registers its
// own NotifyObject handler.

#include "CppScripts.h"
#include "ScriptMessages.h"
#include "LuaAIMachine.h"

class LuaAIScript : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnHit(Entity* self, GameMessages::OnHit& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnDie(Entity* self, GameMessages::DieEvent& event);
	void OnUpdate(Entity* self) override;
	// The waypoints of its path: the global onArrived (o_WayPointEvents)
	void OnWaypointReached(Entity* self, uint32_t waypointIndex) override;
	// o_onEvent onFireEvent: startpath
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
	// o_onEvent onNotifyObject: GoHome
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);

	// The machine running on this entity, or nullptr
	static LuaAI::Machine* GetMachine(const Entity* self);

protected:
	// loadOnce, getVarables, CreateStates and oStart
	static void StartLuaAI(Entity* self, const LuaAI::Settings& settings);

	// The global onTimerDone: o_onEvent's unless the original has its own
	virtual void OnLuaTimerDone(Entity* self, const std::string& timerName);
	// The global onDie: o_main's does nothing
	virtual void OnLuaDie(Entity* self, Entity* killer) {}

public:
	// onTemplateCustomStateEnter / onTemplateCustomStateArrived: a script with either sets
	// Settings::hasCustomState and overrides them
	virtual void OnTemplateCustomStateEnter(Entity* self) {}
	virtual void OnTemplateCustomStateArrived(Entity* self) {}
};

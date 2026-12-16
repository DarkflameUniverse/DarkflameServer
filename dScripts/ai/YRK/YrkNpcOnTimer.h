#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

/**
 * L_YRK_NPC_ON_TIMER.lua: the Portabello citizens and the generic ZP NPCs. They walk their attached path, run each
 * waypoint's actions themselves (delay, emote, pathspeed), wave at players who come within 20, and run at speed 5
 * when told "npc_panic" until told "npc_idle".
 *
 * Three states: idle (pathing speed 0.75, waves), WayPointEvent (runs the waypoint's actions one by one, waves as
 * idle does) and run (pathing speed 5, goes straight on at each waypoint).
 */
class YrkNpcOnTimer : public CppScripts::Script {
public:
	enum class State : int32_t { Idle, Run, WayPointEvent };

	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnWaypointReached(Entity* self, uint32_t waypointIndex) override;

	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);

	static State GetState(const Entity* self);

private:
	static void SetState(Entity* self, State state);
	static void WayPointEventEnter(Entity* self);
	static void WayPointEventFunc(Entity* self, const std::string& name, const std::string& value);
	static void SetPathingSpeed(Entity* self, float speed);
	static void ContinueWaypoints(Entity* self);
};

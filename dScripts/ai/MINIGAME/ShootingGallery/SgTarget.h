#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "ZoneFile.h"

/**
 * A shooting gallery target (SG_TARGET.lua, which every gallery's cannon sets as its targets' custom_script_server): its explode
 * factor, its score, and what it does at the waypoints of its path. At the last one it tells the cannon
 * (FinishedPath, the cannon spawns the next one) and dies silently a moment later; at the others it may change speed
 * and plays the animation a PlayAim action names.
 */
class SgTarget : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void OnWaypointReached(Entity* self, uint32_t waypointIndex) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

	// The points a hit gives (the script's GetActivityPoints: its spawn data's score).
	// Also writes them as user data 5 of the zone control's activity user on the target's own activity, if it has one.
	static int32_t GetActivityPoints(Entity* self);
	// The animation a waypoint's first action names when that action is PlayAim, else empty
	static std::string GetPlayAimAnimation(const PathWaypoint& waypoint);
	// Whether it died silently at the end of its path (that is no hit)
	static bool DiedSilently(Entity* self);
private:
	void NotifyParentToRespawn(Entity* self);
	void ChangeSpeed(Entity* self);
	void SetPathingSpeed(Entity* self, float speed);
};

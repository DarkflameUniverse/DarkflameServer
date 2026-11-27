#pragma once
#include "CppScripts.h"

/**
 * A GF shooting gallery target (SG_TARGET.lua, set by the cannon as the target's custom_script_server): its explode
 * factor, its score, and what it does at the waypoints of its path. At the last one it tells the cannon
 * (FinishedPath, the cannon spawns the next one) and dies silently a moment later; at the others it may change speed.
 */
class SgTarget : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void OnWaypointReached(Entity* self, uint32_t waypointIndex) override;
	void OnTimerDone(Entity* self, std::string timerName) override;

	// The points a hit gives (the script's GetActivityPoints: its spawn data's score; the spawn data has no time score)
	static int32_t GetActivityPoints(Entity* self);
	// Whether it died silently at the end of its path (that is no hit)
	static bool DiedSilently(Entity* self);
private:
	void NotifyParentToRespawn(Entity* self);
	void ChangeSpeed(Entity* self);
};

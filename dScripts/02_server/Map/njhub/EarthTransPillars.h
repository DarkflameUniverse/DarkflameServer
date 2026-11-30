#pragma once
#include "CppScripts.h"

// L_EARTH_TRANS_PILLARS.lua: a pillar in the NJ monastery's earth transition (LOTs 14447, 14449), a mover between its
// top (waypoint 0) and its bottom (waypoint 1). Its client script tells it when the local player gets on
// ("PlayerOnPillar") and off ("PlayerOffPillar"): with someone on it, it sinks; when the last one is off, or every
// 5 s finds that the players on it are gone, it rises again.
class EarthTransPillars : public CppScripts::Script {
public:
	void OnFireEventServerSide(Entity* self, Entity* sender, std::string args, int32_t param1, int32_t param2, int32_t param3) override;
	void OnTimerDone(Entity* self, std::string timerName) override;
private:
	static void MovePillarUp(Entity* self);
};

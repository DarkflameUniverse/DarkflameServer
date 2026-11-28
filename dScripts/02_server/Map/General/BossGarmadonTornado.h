#pragma once
#include "CppScripts.h"

// L_BOSS_GARMADON_TORNADO.lua (LOT 16807): the Fire Temple boss's tornado, a moving platform on the BossTornadoPath_
// paths. The boss manager tells it to find a path (FindAPath), which element it is (NewElement) and to stop
// (StopPathing). It takes a random path at each path's end, smashes the built rails and other quick builds of faction
// 130 it touches, casts skill 1741 on the players it touches, and every so often (sooner the later the element) drops
// a bomb (LOT 16891) where a random player in the boss game space stands.
class BossGarmadonTornado : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void OnNotifyObject(Entity* self, Entity* sender, const std::string& name, int32_t param1 = 0, int32_t param2 = 0) override;
	void OnPlatformAtLastWaypoint(Entity* self) override;
	void OnProximityUpdate(Entity* self, Entity* entering, std::string name, std::string status) override;
	void OnTimerDone(Entity* self, std::string timerName) override;
	// The bomb wait for an element: a whole number of seconds from half its delay to its delay
	static int32_t BombDelay(const std::string& element);
private:
	static void PickPath(Entity* self);
	static void StartBombTimer(Entity* self);
	static void PickAPlayer(Entity* self);
};

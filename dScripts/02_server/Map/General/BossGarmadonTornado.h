#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// L_BOSS_GARMADON_TORNADO.lua (LOT 16807): the Fire Temple boss's tornado, a moving platform on the BossTornadoPath_
// paths. The boss manager tells it to find a path (FindAPath), which element it is (NewElement) and to stop
// (StopPathing). It takes a random path at each path's end, smashes the built rails and other quick builds of faction
// 130 it touches, casts skill 1741 on the players it touches, and every so often (sooner the later the element) drops
// a bomb (LOT 16891) where a random player in the boss game space stands.
class BossGarmadonTornado : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);
	void OnPlatformAtLastWaypoint(Entity* self, GameMessages::PlatformAtLastWaypoint& msg);
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	// The bomb wait for an element: a whole number of seconds from half its delay to its delay
	static int32_t BombDelay(const std::string& element);
private:
	static void PickPath(Entity* self);
	static void StartBombTimer(Entity* self);
	static void PickAPlayer(Entity* self);
};

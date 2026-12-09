#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// WBL_Frog_Bridge (Portabello): the frog puts its tongue out as a bridge (the four FrogBridge pieces move to their
// second waypoint) when a player who finished mission 946 comes near, then pulls it back piece by piece
class WblFrogBridge : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	static void StickOutTongue(Entity* self);
	static void MovePiece(int piece, uint32_t waypoint);
};

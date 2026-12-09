#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "FvRacePillarServer.h"

class FvRacePillarABCServer : public FvRacePillarServer {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	const LOT m_PillarA = 11946;
	const LOT m_PillarB = 11947;
	const LOT m_PillarC = 11948;
	const LOT m_Dragon = 11898;
};

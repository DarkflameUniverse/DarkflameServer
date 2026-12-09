#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "FvRacePillarServer.h"

class FvRacePillarDServer : public FvRacePillarServer {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
private:
	const LOT m_PillarD = 11949;
	const LOT m_Dragon = 11898;
};

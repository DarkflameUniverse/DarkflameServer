#pragma once
#include "ScriptMessages.h"
#include "ActivityManager.h"
#include "02_server/Map/Property/AG_Small/ZoneAgProperty.h"

class ZoneAgSpiderQueen : public ZoneAgProperty, public ActivityManager {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnPlayerExit(Entity* self, GameMessages::PlayerExit& msg);
	void BasePlayerLoaded(Entity* self, Entity* player) override;
	void SetGameVariables(Entity* self) override;
protected:
	std::string destroyedCinematic = "DesMaelstromInstance";
	const LOT chestObject = 16318;
};

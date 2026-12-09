#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// L_FIRE_TRANS_ROCKS_MANAGER.lua: the manager of the rocks in the NJ monastery's fire transition. Once all the rocks of
// its RockGroup are there (NumberOfRocks, 3) it sends them up 5 s later, and each time all of them are back down it
// sends them up again after 1 s.
class FireTransRocksManager : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	void CheckForRocks(Entity* self);
	void SendRocksUp(Entity* self);
};

#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class Spawner;

// L_KILL_COUNTER_UTIL.lua: counts the deaths of what its spawner networks (spawnNw1, spawnNw2, ...) spawn, from min
// (0) to max (the networks' max_to_spawn when not set). At max it fires maxHit_event at maxHit_group and stops
// listening (unless bAutoShutoff is false); back at min it fires minHit_event at minHit_group. Events it is sent by
// name (a config value: increment, decrement, stopNotifies, startNotifies, reset) work the counter. Scripts that extend
// it act on the limits in ProcessEvent.
class KillCounterUtil : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
protected:
	// Reached max (true) or min (false)
	virtual void ProcessEvent(Entity* self, bool upperLimitReached) {}
	void ModifyCounter(Entity* self, const std::string& modType);
private:
	void SpawnerNotifies(Entity* self, bool subscribe);
	void ResetCounter(Entity* self);
	void SendEvent(Entity* self, bool upperLimitReached);
	static std::vector<Spawner*> SpawnNetworks(Entity* self);
};

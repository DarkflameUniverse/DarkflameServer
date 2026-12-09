#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

// L_WAVES_MANAGER_SERVER.lua: the Fire Temple waves room. The first touch starts wave 1: each enemy kind's spawner
// network (Waves_<name>_Spawner) gets its count for the team size, the spinners of that kind (group WavesSpinner<name>)
// are sent SpawnEnemies, and the manager listens for each to be sent SpawnedEnemiesDead (the spinners send it to their
// own group once their enemies are dead). When the last is, the players in the room see the door camera, the wave's
// door indicator lights, and the next wave starts after the camera; after the last wave the door and the elevator
// spinner are turned on.
class WavesManagerServer : public CppScripts::Script {
public:
	struct Enemy {
		std::string name;
		int32_t largeNum;
		int32_t smallNum;
	};
	static const std::vector<std::vector<Enemy>>& Waves();

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;

	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
	void NotifyFireEvent(Entity* self, Entity* other, const std::string& args) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	void ActivateWaveSpinners(Entity* self, int32_t waveNum);
	static void PlayCamera(Entity* self, const std::u16string& cine);
};

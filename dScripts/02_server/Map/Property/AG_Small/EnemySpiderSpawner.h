#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

/*
------------------------------------------------------

-- L_ENEMY_SPIDER_SPAWNER.lua

-- Spawns a spider from the egg
-- created abeechler... 5/11/11

-- ported Max 26/07/2020

------------------------------------------------------
*/

class EnemySpiderSpawner final : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

private:
	void SpawnSpiderling(Entity* self);

private:
	float hatchTime = 2.0f;       //How long after full wave preparation will it take to hatch an egg ?
	float spawnTime = 2.0f;       //Once spawning begins, how long until we create Spiderlings ?
};


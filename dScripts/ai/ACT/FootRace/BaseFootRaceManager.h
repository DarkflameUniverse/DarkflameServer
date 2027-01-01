#pragma once
#include "ActivityManager.h"
#include "CppScripts.h"

class BaseFootRaceManager : public ActivityManager {
	void OnStartup(Entity* self) override;
	void OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) override;
};

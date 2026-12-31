#pragma once
#include "CppScripts.h"

class BootyDigServer : public CppScripts::Script {
	void OnStartup(Entity* self) override;
	void OnPlayerLoaded(Entity* self, Entity* player) override;
	void OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) override;
};

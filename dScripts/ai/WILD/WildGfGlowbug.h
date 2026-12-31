#pragma once
#include "CppScripts.h"

class WildGfGlowbug : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) override;
	void OnUse(Entity* self, Entity* user) override;
};

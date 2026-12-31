#pragma once
#include "CppScripts.h"

class PropertyBankInteract : public CppScripts::Script {
	void OnStartup(Entity* self) override;
	void OnPlayerLoaded(Entity* self, Entity* player) override;
	void OnUse(Entity* self, Entity* user) override;
	void OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) override;
};

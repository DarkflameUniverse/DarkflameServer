#pragma once
#include "CppScripts.h"

class BankInteractServer : public CppScripts::Script
{
public:
	void OnUse(Entity* self, Entity* user) override;
	void OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) override;
};

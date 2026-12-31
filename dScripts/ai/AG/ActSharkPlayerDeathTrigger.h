#pragma once
#include "CppScripts.h"

class ActSharkPlayerDeathTrigger : public CppScripts::Script
{
public:
	void OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) override;
};


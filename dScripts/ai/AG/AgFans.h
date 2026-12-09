#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class AgFans : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
private:
	void ToggleFX(Entity* self, bool hit);
};


#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class GfParrotCrash : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
private:
	const uint32_t m_SlowSkillID = 795;
	const uint32_t m_SlowBehaviorID = 14214;
	const uint32_t m_UnslowSkillID = 796;
	const uint32_t m_UnslowBehaviorID = 14215;
};


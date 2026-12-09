#include "GfParrotCrash.h"
#include "GeneralUtils.h"
#include "SkillComponent.h"
#include "Entity.h"
#include "Logger.h"

void GfParrotCrash::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GfParrotCrash::OnFireEventServerSide>();
}

void GfParrotCrash::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	auto* skillComponent = self->GetComponent<SkillComponent>();
	if (args == "Slow") {
		skillComponent->CalculateBehavior(m_SlowSkillID, m_SlowBehaviorID, sender->GetObjectID());
	} else if (args == "Unslow") {
		skillComponent->CalculateBehavior(m_UnslowSkillID, m_UnslowBehaviorID, sender->GetObjectID());
	}
}

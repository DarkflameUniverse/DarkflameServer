#include "AgBugsprayer.h"
#include "SkillComponent.h"

void AgBugsprayer::OnQuickBuildComplete(Entity* self, Entity* target) {
	self->AddTimer("castSkill", 1);
	self->SetOwnerOverride(target->GetObjectID());
}

void AgBugsprayer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgBugsprayer::OnTimerDone>();
}

void AgBugsprayer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "castSkill") {
		auto* skillComponent = self->GetComponent<SkillComponent>();

		if (skillComponent == nullptr) return;

		skillComponent->CalculateBehavior(1435, 36581, LWOOBJID_EMPTY);
	}
}

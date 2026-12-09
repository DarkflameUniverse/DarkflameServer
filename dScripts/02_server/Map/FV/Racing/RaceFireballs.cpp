#include "RaceFireballs.h"
#include "GeneralUtils.h"
#include "SkillComponent.h"

void RaceFireballs::OnStartup(Entity* self) {
	self->AddTimer("fire", GeneralUtils::GenerateRandomNumber<float>(3.0f, 10.0f));
}

void RaceFireballs::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&RaceFireballs::OnTimerDone>();
}

void RaceFireballs::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "fire") {
		auto* skillComponent = self->GetComponent<SkillComponent>();
		if (skillComponent) skillComponent->CastSkill(894);
		self->AddTimer("fire", GeneralUtils::GenerateRandomNumber<float>(3.0f, 10.0f));

	}
}

#include "AgTurret.h"
#include "DestroyableComponent.h"
#include "GameMessages.h"
#include "eStateChangeType.h"

void AgTurret::OnStartup(Entity* self) {
	// Immune to knockbacks and pulls
	auto* destroyableComponent = self->GetComponent<DestroyableComponent>();
	if (destroyableComponent) destroyableComponent->SetStatusImmunity(eStateChangeType::PUSH, false, false, true, false, false, false, false, false, true);

	// TODO: do this legit way
	self->AddTimer("killTurret", 20.0f);
}

void AgTurret::OnTimerDone(Entity* self, std::string timerName) {
	if (timerName == "killTurret") {
		self->ScheduleKillAfterUpdate();
	}
}

void AgTurret::OnQuickBuildStart(Entity* self, Entity* user) {
	GameMessages::SendLockNodeRotation(self, "base");
}

#include "AllCrateChicken.h"
#include "Entity.h"

void AllCrateChicken::OnStartup(Entity* self) {
	self->AddTimer("KillRooster", 4.2f);
}

void AllCrateChicken::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AllCrateChicken::OnTimerDone>();
}

void AllCrateChicken::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "KillRooster") {
		self->ScheduleKillAfterUpdate();
	}
}

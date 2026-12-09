#include "NtDarkitectRevealServer.h"
#include "Darkitect.h"
#include "MissionComponent.h"

void NtDarkitectRevealServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtDarkitectRevealServer::OnUse>();
}

void NtDarkitectRevealServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	Darkitect Baron;
	Baron.Reveal(self, user);

	auto* missionComponent = user->GetComponent<MissionComponent>();

	if (missionComponent != nullptr) {
		missionComponent->ForceProgressTaskType(1344, 1, 14293);
	}
}

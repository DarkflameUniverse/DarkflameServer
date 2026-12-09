#include "AmBridge.h"
#include "GeneralUtils.h"
#include "EntityManager.h"

void AmBridge::OnStartup(Entity* self) {

}

void AmBridge::OnQuickBuildComplete(Entity* self, Entity* target) {
	const auto consoles = Game::entityManager->GetEntitiesInGroup("Console" + GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"bridge")));

	if (consoles.empty()) {
		return;
	}

	auto* console = consoles[0];

	console->NotifyObject(self, "BridgeBuilt");

	self->AddTimer("SmashBridge", 50);
}

void AmBridge::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AmBridge::OnTimerDone>();
}

void AmBridge::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName != "SmashBridge") {
		return;
	}

	self->Smash(self->GetObjectID(), eKillType::VIOLENT);
}

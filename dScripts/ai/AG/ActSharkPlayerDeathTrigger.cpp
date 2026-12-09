#include "ActSharkPlayerDeathTrigger.h"
#include "GeneralUtils.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "Entity.h"

void ActSharkPlayerDeathTrigger::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&ActSharkPlayerDeathTrigger::OnFireEventServerSide>();
}

void ActSharkPlayerDeathTrigger::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args == "achieve") {
		auto missionComponent = sender->GetComponent<MissionComponent>();
		if (!missionComponent) return;

		// This check is only needed because dlu doesnt have proper collision checks on rotated phantom physics
		if (sender->GetIsDead() || !sender->GetPlayerReadyForUpdates()) return; //Don't kill already dead players or players not ready
		
		missionComponent->Progress(eMissionTaskType::SCRIPT, 8419);

		if (sender->GetCharacter()) {
			sender->Smash(self->GetObjectID(), eKillType::VIOLENT, u"big-shark-death");
		}
	}
}

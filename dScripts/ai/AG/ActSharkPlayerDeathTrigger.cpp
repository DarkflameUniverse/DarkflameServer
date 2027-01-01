#include "ActSharkPlayerDeathTrigger.h"
#include "GameMessages.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "Entity.h"

void ActSharkPlayerDeathTrigger::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	if (event.args == "achieve") {
		auto missionComponent = player.GetComponent<MissionComponent>();
		if (!missionComponent) return;

		// This check is only needed because dlu doesnt have proper collision checks on rotated phantom physics
		if (player.GetIsDead() || !player.GetPlayerReadyForUpdates()) return; //Don't kill already dead players or players not ready
		
		missionComponent->Progress(eMissionTaskType::SCRIPT, 8419);

		if (player.GetCharacter()) {
			player.Smash(self.GetObjectID(), eKillType::VIOLENT, u"big-shark-death");
		}
	}
}

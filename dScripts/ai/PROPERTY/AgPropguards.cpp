#include "AgPropguards.h"
#include "FlagComponent.h"
#include "Character.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "EntityManager.h"
#include "dZoneManager.h"
#include "eMissionState.h"
#include "SpawnerMessages.h"

void AgPropguards::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgPropguards::OnMissionDialogueOK>();
}

void AgPropguards::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	auto* const flagComponent = target->GetComponent<FlagComponent>();
	if (flagComponent == nullptr)
		return;

	const auto flag = GetFlagForMission(missionID);
	if (flag == 0)
		return;

	if ((missionState == eMissionState::AVAILABLE || missionState == eMissionState::ACTIVE)
		&& !flagComponent->GetFlag(flag)) {
		// If the player just started the mission, play a cinematic highlighting the target
		GameMessages::PlayCinematic cinematic;
		cinematic.target = target->GetObjectID();
		cinematic.pathName = u"MissionCam";
		cinematic.Send(target->GetSystemAddress());
	} else if (missionState == eMissionState::READY_TO_COMPLETE) {
		// Makes the guard disappear once the mission has been completed
		const auto zoneControlID = Game::entityManager->GetZoneControlEntity()->GetObjectID();
		GameMessages::NotifyClientObject(zoneControlID, u"GuardChat", 0, 0, self->GetObjectID(), "").Send(UNASSIGNED_SYSTEM_ADDRESS);

		self->AddCallbackTimer(5.0f, [self]() {
			auto spawnerName = self->GetVar<std::string>(u"spawner_name");
			if (spawnerName.empty())
				spawnerName = "Guard";

			auto spawners = Game::zoneManager->GetSpawnerIDsByName(spawnerName);
			for (const auto spawner : spawners) {
				GameMessages::SpawnerDeactivate().Send(spawner);
			}

			self->Smash();
			});
	}
}

int32_t AgPropguards::GetFlagForMission(uint32_t missionID) {
	switch (missionID) {
	case 872:
		return 97;
	case 873:
		return 98;
	case 874:
		return 99;
	case 1293:
		return 118;
	case 1322:
		return 122;
	default:
		return 0;
	}
}

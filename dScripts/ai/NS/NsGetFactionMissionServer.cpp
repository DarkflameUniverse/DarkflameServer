#include "NsGetFactionMissionServer.h"
#include "FlagComponent.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "MissionComponent.h"
#include "Character.h"
#include "eReplicaComponentType.h"
#include "ePlayerFlag.h"

void NsGetFactionMissionServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NsGetFactionMissionServer::OnRespondToMission>();
}

void NsGetFactionMissionServer::OnRespondToMission(Entity* self, GameMessages::RespondToMissionEvent& event) {
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] Entity* player = Game::entityManager->GetEntity(event.msg.playerID);
	[[maybe_unused]] int reward = event.msg.rewardItem;
	if (missionID != 474) return;

	if (reward != LOT_NULL) {
		std::vector<int> factionMissions;
		int celebrationID = -1;
		int32_t flagID = -1;

		if (reward == 6980) {
			// Venture League
			factionMissions = { 555, 556 };
			celebrationID = 14;
			flagID = 46;
		} else if (reward == 6979) {
			// Assembly
			factionMissions = { 544, 545 };
			celebrationID = 15;
			flagID = 47;
		} else if (reward == 6981) {
			// Paradox
			factionMissions = { 577, 578 };
			celebrationID = 16;
			flagID = 48;
		} else if (reward == 6978) {
			// Sentinel
			factionMissions = { 566, 567 };
			celebrationID = 17;
			flagID = 49;
		}

		factionMissions.push_back(778);

		if (celebrationID != -1) {
			GameMessages::StartCelebrationEffect celebration;
			celebration.target = player->GetObjectID();
			celebration.celebrationID = celebrationID;
			celebration.SendToClient(player->GetSystemAddress());
		}

		if (flagID != -1) {
			auto* const flagComponent = player->GetComponent<FlagComponent>();
			if (flagComponent) {
				flagComponent->SetFlag(ePlayerFlag::JOINED_A_FACTION, true);
				flagComponent->SetFlag(flagID, true);
			}
		}

		MissionComponent* mis = static_cast<MissionComponent*>(player->GetComponent(eReplicaComponentType::MISSION));

		for (int mission : factionMissions) {
			mis->AcceptMission(mission);
			mis->CompleteMission(mission);
		}
	}
}

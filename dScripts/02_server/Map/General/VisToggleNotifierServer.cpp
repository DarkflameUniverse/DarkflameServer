#include "VisToggleNotifierServer.h"
#include "eMissionState.h"
#include "Game.h"
#include "dZoneManager.h"
#include "ObjectMessages.h"

void VisToggleNotifierServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&VisToggleNotifierServer::OnMissionDialogueOK>();
}

void VisToggleNotifierServer::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionId = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	auto itr = m_GameVariables.find(missionId);
	if (itr != m_GameVariables.end()) {
		bool visible = true;
		if (missionState == eMissionState::READY_TO_COMPLETE || missionState == eMissionState::COMPLETE_READY_TO_COMPLETE) {
			visible = false;
		}

		auto spawners = Game::zoneManager->GetSpawnersByName(itr->second);
		if (spawners.empty()) return;
		for (const auto spawner : spawners) {
			const auto& spawnedObjIds = spawner->GetSpawnedObjectIDs();
			for (const auto& objId : spawnedObjIds) {
				GameMessages::NotifyClientObject(objId, u"SetVisibility", visible).Send(UNASSIGNED_SYSTEM_ADDRESS);
			}
		}
	}
}

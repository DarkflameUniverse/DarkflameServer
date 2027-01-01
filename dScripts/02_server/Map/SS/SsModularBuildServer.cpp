#include "SsModularBuildServer.h"
#include "MissionComponent.h"
#include "eMissionState.h"

void SsModularBuildServer::OnModularBuildExit(Entity* self, Entity* player, bool bCompleted, std::vector<LOT> modules) {
	int missionNum = 1732;

	if (bCompleted) {
		auto* const mission = player->GetComponent<MissionComponent>();
		if (!mission) return;

		const auto* const rocketMission = mission->GetMission(missionNum);
		if (rocketMission && rocketMission->GetMissionState() == eMissionState::ACTIVE) {
			mission->ForceProgress(missionNum, 2478, 1);
		}
	}
}

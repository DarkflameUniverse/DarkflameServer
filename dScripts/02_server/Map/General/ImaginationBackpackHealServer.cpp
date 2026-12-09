#include "ImaginationBackpackHealServer.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "eMissionState.h"

void ImaginationBackpackHealServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&ImaginationBackpackHealServer::OnSkillEventFired>();
}

void ImaginationBackpackHealServer::OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg) {
	[[maybe_unused]] Entity* caster = msg.caster;
	[[maybe_unused]] const std::string& message = msg.message;
	if (message == "CastImaginationBackpack") {
		auto healMission = self->GetVar<int32_t>(u"FXOffMis");
		if (healMission == 0)
			healMission = self->GetVar<int32_t>(u"FXOnMis");
		if (healMission == 0)
			return;

		auto* missionComponent = caster->GetComponent<MissionComponent>();
		if (missionComponent != nullptr && missionComponent->GetMissionState(healMission) == eMissionState::ACTIVE) {
			missionComponent->Progress(eMissionTaskType::SCRIPT, self->GetLOT());
			GameMessages::NotifyClientObject(self->GetObjectID(), u"ClearMaelstrom", 0, 0, caster->GetObjectID(), "").Send(caster->GetSystemAddress());
		}
	}
}

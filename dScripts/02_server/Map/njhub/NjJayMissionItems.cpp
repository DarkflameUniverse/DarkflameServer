#include "NjJayMissionItems.h"

void NjJayMissionItems::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	NjNPCMissionSpinjitzuServer::RegisterMessages(registrar);
	NPCAddRemoveItem::RegisterMessages(registrar);
	registrar.Register<&NjJayMissionItems::OnMissionDialogueOK>();
}

void NjJayMissionItems::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	NjNPCMissionSpinjitzuServer::OnMissionDialogueOK(self, event);
	NPCAddRemoveItem::OnMissionDialogueOK(self, event);
}

std::map<uint32_t, std::vector<ItemSetting>> NjJayMissionItems::GetSettings() {
	return {
		{1789, {{{14474},false, true}}},
		{1927, {{{14493},false, true}}}
	};
}

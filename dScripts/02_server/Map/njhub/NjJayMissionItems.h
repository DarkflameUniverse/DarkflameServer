#pragma once
#include "ScriptMessages.h"
#include "NjNPCMissionSpinjitzuServer.h"
#include "NPCAddRemoveItem.h"
#include <vector>
#include <map>

class NjJayMissionItems : public NjNPCMissionSpinjitzuServer, public NPCAddRemoveItem {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
	std::map<uint32_t, std::vector<ItemSetting>> GetSettings() override;
};

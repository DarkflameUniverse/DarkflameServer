#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

struct ItemSetting {
	std::vector<LOT> items; // The items to add/remove
	bool add;               // Add items on mission accept
	bool remove;            // Remove items on mission complete
};

/**
 * Scripts that allows for the addition and removal of sets of items by an NPC
 */
class NPCAddRemoveItem : virtual public CppScripts::Script {
protected:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
	virtual std::map<uint32_t, std::vector<ItemSetting>> GetSettings();
private:
	void OnStartup(Entity* self) override;
	std::map<uint32_t, std::vector<ItemSetting>> m_MissionItemSettings;
};

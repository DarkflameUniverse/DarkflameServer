#include "NPCAddRemoveItem.h"
#include "InventoryComponent.h"
#include "eMissionState.h"

void NPCAddRemoveItem::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NPCAddRemoveItem::OnMissionDialogueOK>();
}

void NPCAddRemoveItem::OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event) {
	[[maybe_unused]] Entity* target = event.sender;
	[[maybe_unused]] int missionID = event.msg.missionID;
	[[maybe_unused]] eMissionState missionState = event.msg.iMissionState;
	auto* inventory = target->GetComponent<InventoryComponent>();
	if (inventory == nullptr)
		return;

	for (const auto& missionSetting : m_MissionItemSettings) {
		if (missionSetting.first == missionID) {
			for (const auto& itemSetting : missionSetting.second) {
				for (const auto& lot : itemSetting.items) {
					if (itemSetting.add && (missionState == eMissionState::AVAILABLE || missionState == eMissionState::COMPLETE_AVAILABLE)) {
						inventory->AddItem(lot, 1, eLootSourceType::NONE);
					} else if (itemSetting.remove && (missionState == eMissionState::READY_TO_COMPLETE || missionState == eMissionState::COMPLETE_READY_TO_COMPLETE)) {
						inventory->RemoveItem(lot, 1, eInventoryType::ALL);
					}
				}
			}
		}
	}
}

std::map<uint32_t, std::vector<ItemSetting>> NPCAddRemoveItem::GetSettings() {
	return std::map<uint32_t, std::vector<ItemSetting>>();
}

void NPCAddRemoveItem::OnStartup(Entity* self) {
	m_MissionItemSettings = GetSettings();
}

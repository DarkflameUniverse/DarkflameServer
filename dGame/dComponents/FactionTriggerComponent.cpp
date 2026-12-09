#include "FactionTriggerComponent.h"

#include "Entity.h"
#include "GameMessages.h"
#include "InventoryComponent.h"

void FactionTriggerComponent::Startup() {
	RegisterMsg(&FactionTriggerComponent::MsgCheckTriggersAndFireIfNeeded);
}

bool FactionTriggerComponent::MsgCheckTriggersAndFireIfNeeded(GameMessages::CheckTriggersAndFireIfNeeded& check) {
	using Trigger = GameMessages::CheckTriggersAndFireIfNeeded;
	SetTriggerStat stat;
	switch (check.triggerType) {
	case Trigger::Health: stat = SetTriggerStat::Health; break;
	case Trigger::Armor: stat = SetTriggerStat::Armor; break;
	case Trigger::Imagination: stat = SetTriggerStat::Imagination; break;
	default: return true;
	}

	auto* const inventory = m_Parent->GetComponent<InventoryComponent>();
	if (inventory) inventory->TriggerSetStat(stat, check.param2);
	return true;
}

#include "FactionTriggerComponent.h"

#include "CppScripts.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "InventoryComponent.h"
#include "InventoryMessages.h"

#include <algorithm>

void FactionTriggerComponent::Startup() {
	RegisterMsg(&FactionTriggerComponent::MsgCheckTriggersAndFireIfNeeded);
	RegisterMsg(&FactionTriggerComponent::MsgItemEquipped);
	RegisterMsg(&FactionTriggerComponent::MsgAddStatTrigger);
	RegisterMsg(&FactionTriggerComponent::MsgAddStatTriggerChild);
}

bool FactionTriggerComponent::Holds(const StatTrigger& trigger, const int32_t statValue, const int32_t totalValue) {
	int32_t value = statValue;
	if (trigger.isPercent) {
		if (totalValue <= 0) return false;
		value = static_cast<int32_t>(static_cast<int64_t>(statValue) * 100 / totalValue);
	}
	switch (trigger.op) {
	case eStatTriggerOperator::EQUAL: return value == trigger.value;
	case eStatTriggerOperator::NOT_EQUAL: return value != trigger.value;
	case eStatTriggerOperator::GREATER: return value > trigger.value;
	case eStatTriggerOperator::GREATER_EQUAL: return value >= trigger.value;
	case eStatTriggerOperator::LESS: return value < trigger.value;
	case eStatTriggerOperator::LESS_EQUAL: return value <= trigger.value;
	default: return false;
	}
}

bool FactionTriggerComponent::MsgCheckTriggersAndFireIfNeeded(GameMessages::CheckTriggersAndFireIfNeeded& check) {
	using Trigger = GameMessages::CheckTriggersAndFireIfNeeded;
	const auto stat = static_cast<eStatTriggerStat>(check.triggerType);
	if (stat != eStatTriggerStat::HEALTH && stat != eStatTriggerStat::ARMOR && stat != eStatTriggerStat::IMAGINATION) return true;

	// A player's equipped item sets
	if (auto* const inventory = m_Parent->GetComponent<InventoryComponent>()) {
		const auto setStat = check.triggerType == Trigger::Health ? SetTriggerStat::Health
			: check.triggerType == Trigger::Armor ? SetTriggerStat::Armor : SetTriggerStat::Imagination;
		inventory->TriggerSetStat(setStat, check.param2);
	}

	// This item's own triggers: only while it is equipped and its owner's inventory is ready
	auto* const owner = m_Parent->GetOwner();
	const auto* const ownerInventory = owner && owner != m_Parent ? owner->GetComponent<InventoryComponent>() : nullptr;
	if (m_Equipped && ownerInventory && ownerInventory->IsInventoryReady()) {
		for (const auto& trigger : m_StatTriggers) {
			if (trigger.stat != stat || !Holds(trigger, check.param2, check.param3)) continue;
			GameMessages::StatEventTriggered event;
			event.target = m_Parent->GetObjectID();
			event.Sender = m_Parent->GetObjectID();
			event.Parent = owner->GetObjectID();
			event.Name = trigger.name;
			event.Stat = stat;
			event.OldValue = check.param1;
			event.StatValue = check.param2;
			event.TotalValue = check.param3;
			// Posted to the item, not handled at once
			const auto itemID = m_Parent->GetObjectID();
			m_Parent->AddCallbackTimer(STAT_EVENT_DELAY, [itemID, event]() mutable {
				if (auto* const item = Game::entityManager->GetEntity(itemID)) item->HandleMsg(event);
			});
		}
	}

	// The item objects that added stat triggers
	const auto children = m_StatTriggerChildren;
	for (const auto childID : children) {
		if (childID == m_Parent->GetObjectID()) continue;
		auto* const child = Game::entityManager->GetEntity(childID);
		if (!child) continue;
		auto childCheck = check;
		childCheck.target = childID;
		child->HandleMsg(childCheck);
	}
	return true;
}

bool FactionTriggerComponent::MsgItemEquipped(GameMessages::ItemEquipped& msg) {
	if (msg.bIsEquipped == m_Equipped) return false;
	m_Equipped = msg.bIsEquipped;
	auto* const owner = m_Parent->GetOwner();
	auto* const script = m_Parent->GetScript();
	if (m_Equipped) {
		GameMessages::FactionTriggerItemEquipped equipped;
		equipped.target = m_Parent->GetObjectID();
		m_Parent->HandleMsg(equipped);
		// The C++ item scripts act on the owner
		if (script && owner && owner != m_Parent) script->OnFactionTriggerItemEquipped(owner, m_Parent->GetObjectID());
	} else {
		GameMessages::FactionTriggerItemUnequipped unequipped;
		unequipped.target = m_Parent->GetObjectID();
		m_Parent->HandleMsg(unequipped);
		if (script && owner && owner != m_Parent) script->OnFactionTriggerItemUnequipped(owner, m_Parent->GetObjectID());
	}
	return false; // the item's scripts hear of it too
}

bool FactionTriggerComponent::MsgAddStatTrigger(GameMessages::AddStatTrigger& msg) {
	const auto existing = std::find_if(m_StatTriggers.begin(), m_StatTriggers.end(), [&msg](const StatTrigger& trigger) {
		return trigger.name == msg.Name && trigger.stat == msg.Stat;
	});
	const StatTrigger trigger{ msg.Name, msg.Stat, msg.Operator, msg.Value, msg.IsPercent };
	if (existing != m_StatTriggers.end()) *existing = trigger;
	else m_StatTriggers.push_back(trigger);

	// The owner checks this item on its stat changes
	if (auto* const owner = m_Parent->GetOwner(); owner && owner != m_Parent) {
		GameMessages::AddStatTriggerChild child;
		child.target = owner->GetObjectID();
		child.ChildID = m_Parent->GetObjectID();
		owner->HandleMsg(child);
	}
	return true;
}

bool FactionTriggerComponent::MsgAddStatTriggerChild(GameMessages::AddStatTriggerChild& msg) {
	if (std::find(m_StatTriggerChildren.begin(), m_StatTriggerChildren.end(), msg.ChildID) == m_StatTriggerChildren.end()) {
		m_StatTriggerChildren.push_back(msg.ChildID);
	}
	return true;
}

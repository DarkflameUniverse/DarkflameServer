#include "InventoryComponent.h"
#include "ScriptMessages.h"
#include "PropertyEditorComponent.h"
#include "User.h"
#include "PetControlComponent.h"
#include "Profiler.h"
#include "BrickByBrick.h"
#include "Contraband.h"
#include "EconomyLedger.h"

#include <sstream>
#include <algorithm>
#include <limits>
#include <optional>

#include "Entity.h"
#include "Item.h"
#include "Game.h"
#include "dServer.h"
#include "Logger.h"
#include "CDClientManager.h"
#include "CDDeletionRestrictionsTable.h"
#include "eGameMasterLevel.h"
#include <set>
#include "ObjectIDManager.h"
#include "MissionComponent.h"
#include "GameMessages.h"
#include "InventoryMessages.h"
#include "BuildingMessages.h"
#include "Database.h"
#include "CDModularBuildComponentTable.h"
#include "SkillMessages.h"
#include "TeamsComponent.h"
#include <string_view>
#include <array>
#include "eObjectWorldState.h"
#include "EffectsMessages.h"
#include "ZoneMessages.h"
#include "MovementMessages.h"
#include "SkillComponent.h"
#include "Behavior.h"
#include "Character.h"
#include "EntityManager.h"
#include "ItemSet.h"
#include "PetComponent.h"
#include "PossessorComponent.h"
#include "MountControlComponent.h"
#include "PossessableComponent.h"
#include "ModuleAssemblyComponent.h"
#include "HavokVehiclePhysicsComponent.h"
#include "CharacterComponent.h"
#include "ControllablePhysicsComponent.h"
#include "dZoneManager.h"
#include "PropertyManagementComponent.h"
#include "DestroyableComponent.h"
#include "dConfig.h"
#include "eItemType.h"
#include "eUnequippableActiveType.h"
#include "CppScripts.h"
#include "ScriptComponent.h"
#include "eMissionTaskType.h"
#include "eStateChangeType.h"
#include "eUseItemResponse.h"
#include "Mail.h"
#include "ProximityMonitorComponent.h"

#include "CDComponentsRegistryTable.h"
#include "CDInventoryComponentTable.h"
#include "CDScriptComponentTable.h"
#include "CDObjectSkillsTable.h"
#include "CDObjectsTable.h"
#include "CDSkillBehaviorTable.h"
#include "StringifiedEnum.h"
#include "Amf3.h"

#include <ranges>
#include "ObjectLoadState.h"

namespace {
	// The equipped-item entry for a player's item. Live wrote its bound state and its inventory; DLU keeps proxies in
	// ITEM_SETS, which live kept in TEMP_ITEMS (inventory_type TempEquip on every live proxy).
	EquippedItem ToEquippedItem(const Item& item, const bool withConfig) {
		EquippedItem equipped{ item.GetId(), item.GetLot(), item.GetCount(), item.GetSlot() };
		if (withConfig) equipped.config = item.GetConfig();
		equipped.bound = item.GetBound();
		const auto inventoryType = item.GetInventory() ? item.GetInventory()->GetType() : ITEMS;
		equipped.inventoryType = inventoryType == ITEM_SETS ? TEMP_ITEMS : inventoryType;
		return equipped;
	}

	/**
	 * Equipped-item entries for an NPC's CDClient items, as live wrote them: each item's slot is its slot in the
	 * inventory it would be in (models count from 0 in MODELS, proxies from 0 in TEMP_ITEMS), the count is the row's,
	 * and is_bound is set for bind-on-pickup and bind-on-equip items.
	 */
	class NpcEquipSlots {
	public:
		EquippedItem Make(const LOT lot, const uint32_t count, const bool isProxy) {
			const auto& info = Inventory::FindItemComponent(lot);
			const auto inventoryType = isProxy ? TEMP_ITEMS : Inventory::FindInventoryTypeForLot(lot);
			EquippedItem item{ ObjectIDManager::GenerateObjectID(), lot, count, m_NextSlot[inventoryType]++ };
			item.bound = info.isBOP || info.isBOE;
			item.inventoryType = inventoryType;
			return item;
		}
	private:
		std::map<eInventoryType, uint32_t> m_NextSlot;
	};
}

InventoryComponent::InventoryComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&InventoryComponent::OnGetObjectReportInfo);
	RegisterMsg(&InventoryComponent::MsgEquipInventory);
	RegisterMsg(&InventoryComponent::MsgUnEquipInventory);
	RegisterMsg(&InventoryComponent::MsgGetInventoryItemInSlot);
	RegisterMsg(&InventoryComponent::MsgGetInvItemCount);
	RegisterMsg(&InventoryComponent::MsgAddItemToInventory);
	RegisterMsg(&InventoryComponent::MsgGetInventorySize);
	RegisterMsg(&InventoryComponent::MsgGetEquippedItemInfo);
	RegisterMsg(&InventoryComponent::MsgRemoveItemFromInventory);
	RegisterMsg(&InventoryComponent::MsgMoveItemInInventory);
	RegisterMsg(&InventoryComponent::MsgMoveItemBetweenInventoryTypes);
	RegisterMsg(&InventoryComponent::MsgRequestMoveItemBetweenInventoryTypes);
	RegisterMsg(&InventoryComponent::MsgMoveInventoryBatch);
	RegisterMsg(&InventoryComponent::MsgPushEquippedItemsState);
	RegisterMsg(&InventoryComponent::MsgPopEquippedItemsState);
	RegisterMsg(&InventoryComponent::MsgResyncEquipment);
	RegisterMsg(&InventoryComponent::MsgClientItemConsumed);
	RegisterMsg(&InventoryComponent::MsgUseNonEquipmentItem);
	RegisterMsg(&InventoryComponent::MsgSetConsumableItem);
	RegisterMsg(&InventoryComponent::MsgUpdateInventoryGroup);
	RegisterMsg(&InventoryComponent::MsgUpdateInventoryGroupContents);
	RegisterMsg(&InventoryComponent::MsgPickupItem);
	RegisterMsg(&InventoryComponent::MsgCheckPlayerAssemblyForUniqueModuleByLOT);
	this->m_Dirty = true;
	this->m_Equipped = {};
	this->m_Pushed = {};
	this->m_Consumable = LOT_NULL;

	const auto lot = parent->GetLOT();

	if (lot == 1) {
		auto* character = m_Parent->GetCharacter();
		if (character) LoadXml(character->GetXMLDoc());

		CheckProxyIntegrity();
	}
}

// An object's starting inventory from the InventoryComponent rows, with the equipped items (a character's comes from
// its save instead)
void InventoryComponent::LoadDataFromTemplate() {
	const auto lot = m_Parent->GetLOT();
	if (lot == 1) return;

	auto* compRegistryTable = CDClientManager::GetTable<CDComponentsRegistryTable>();
	const auto componentId = compRegistryTable->GetByIDAndType(lot, eReplicaComponentType::INVENTORY);

	auto* inventoryComponentTable = CDClientManager::GetTable<CDInventoryComponentTable>();
	auto items = inventoryComponentTable->Query([=](const CDInventoryComponent entry) { return entry.id == componentId; });

	NpcEquipSlots slots;

	for (const auto& item : items) {
		if (!Inventory::IsValidItem(item.itemid)) continue;
		AddItem(item.itemid, item.count);

		if (!item.equip) continue;

		const auto& info = Inventory::FindItemComponent(item.itemid);

		UpdateSlot(info.equipLocation, slots.Make(static_cast<LOT>(item.itemid), item.count, false));

		// Equip this items proxies.
		auto subItems = info.subItems;

		subItems.erase(std::remove_if(subItems.begin(), subItems.end(), ::isspace), subItems.end());

		if (!subItems.empty()) {
			const auto subItemsSplit = GeneralUtils::SplitString(subItems, ',');

			for (auto proxyLotAsString : subItemsSplit) {
				const auto proxyLOT = static_cast<LOT>(std::stoi(proxyLotAsString));

				const auto& proxyInfo = Inventory::FindItemComponent(proxyLOT);

				// Use item.count since we equip item.count number of the item this is a requested proxy of
				UpdateSlot(proxyInfo.equipLocation, slots.Make(proxyLOT, item.count, true));
			}
		}
	}
}

uint32_t InventoryComponent::GetDefaultInventorySize(const eInventoryType type) {
	switch (type) {
	case eInventoryType::ITEMS: return 20u;
	case eInventoryType::VAULT_MODELS:
	case eInventoryType::VAULT_ITEMS: return 40u;
	case eInventoryType::VENDOR_BUYBACK: return 27u;
	case eInventoryType::DONATION: return 24u;
	default: return 240u;
	}
}

Inventory* InventoryComponent::GetInventory(const eInventoryType type) {
	const auto index = m_Inventories.find(type);

	if (index != m_Inventories.end()) {
		return index->second;
	}

	// Create new empty inventory
	const auto size = GetDefaultInventorySize(type);

	auto* inventory = new Inventory(type, size, {}, this);

	m_Inventories.insert_or_assign(type, inventory);

	return inventory;
}

const std::map<eInventoryType, Inventory*>& InventoryComponent::GetInventories() const {
	return m_Inventories;
}

uint32_t InventoryComponent::GetLotCount(const LOT lot) const {
	uint32_t count = 0;

	for (const auto& inventory : m_Inventories) {
		count += inventory.second->GetLotCount(lot);
	}

	return count;
}

uint32_t InventoryComponent::GetLotCountWithoutBuyBack(const LOT lot) const {
	uint32_t count = 0;

	for (const auto& inventory : m_Inventories) {
		if (inventory.second->GetType() == eInventoryType::VENDOR_BUYBACK) continue;

		count += inventory.second->GetLotCount(lot);
	}

	return count;
}

uint32_t InventoryComponent::GetLotCountNonTransfer(LOT lot, bool includeVault) const {
	uint32_t count = 0;

	for (const auto& inventory : m_Inventories) {
		if (IsTransferInventory(inventory.second->GetType(), includeVault)) continue;

		count += inventory.second->GetLotCount(lot);
	}

	return count;
}

const EquipmentMap& InventoryComponent::GetEquippedItems() const {
	return m_Equipped;
}

void InventoryComponent::AddItem(
	const LOT lot,
	const uint32_t count,
	eLootSourceType lootSourceType,
	eInventoryType inventoryType,
	const LwoNameValue& config,
	const LWOOBJID parent,
	const bool showFlyingLoot,
	bool isModMoveAndEquip,
	const LWOOBJID subKey,
	const eInventoryType inventorySourceType,
	const int32_t sourceType,
	const bool bound,
	int32_t preferredSlot,
	const LootMetrics& metrics) {
	if (count == 0) {
		LOG("Attempted to add 0 of item (%i) to the inventory!", lot);

		return;
	}

	if (!Inventory::IsValidItem(lot)) {
		if (lot > 0) {
			LOG("Attempted to add invalid item (%i) to the inventory!", lot);
		}

		return;
	}

	if (inventoryType == INVALID) {
		inventoryType = Inventory::FindInventoryTypeForLot(lot);
	}

	Contraband::OnItemAdded(m_Parent, lot, count, lootSourceType, inventorySourceType);

	auto* missions = static_cast<MissionComponent*>(this->m_Parent->GetComponent(eReplicaComponentType::MISSION));

	auto* inventory = GetInventory(inventoryType);

	if (!config.values.empty() || bound) {
		const auto slot = preferredSlot != -1 && inventory->IsSlotEmpty(preferredSlot) ? preferredSlot : inventory->FindEmptySlot();

		if (slot == -1) {
			LOG("Failed to find empty slot for inventory (%i)!", inventoryType);

			return;
		}

		auto* item = new Item(lot, inventory, slot, count, config, parent, showFlyingLoot, isModMoveAndEquip, subKey, bound, lootSourceType, metrics);

		if (missions != nullptr && !IsTransferInventory(inventoryType)) {
			missions->Progress(eMissionTaskType::GATHER, lot, LWOOBJID_EMPTY, "", count, IsTransferInventory(inventorySourceType));
		}

		return;
	}

	const auto info = Inventory::FindItemComponent(lot);

	auto left = count;

	int32_t outOfSpace = 0;

	auto stack = static_cast<uint32_t>(info.stackSize);

	bool isBrick = inventoryType == eInventoryType::BRICKS || (stack == 0 && info.itemType == 1);

	// info.itemType of 1 is item type brick
	if (isBrick) {
		stack = UINT32_MAX;
	} else if (stack == 0) {
		stack = 1;
	}

	auto* existing = FindItemByLot(lot, inventoryType);

	if (existing != nullptr) {
		const auto delta = std::min<uint32_t>(left, stack - existing->GetCount());

		left -= delta;

		existing->SetCount(existing->GetCount() + delta, false, true, showFlyingLoot, lootSourceType, metrics);

		if (isModMoveAndEquip) {
			existing->Equip();

			isModMoveAndEquip = false;
		}
	}

	// If we have some leftover and we aren't bricks, make a new stack
	while (left > 0 && (!isBrick || (isBrick && !existing))) {
		const auto size = std::min(left, stack);

		left -= size;

		int32_t slot;

		if (preferredSlot != -1 && inventory->IsSlotEmpty(preferredSlot)) {
			slot = preferredSlot;

			preferredSlot = -1;
		} else {
			slot = inventory->FindEmptySlot();
		}

		if (slot == -1) {
			outOfSpace += size;

			switch (sourceType) {
			case 0:
				Mail::SendMail(m_Parent, "%[MAIL_ACTIVITY_OVERFLOW_HEADER]", "%[MAIL_ACTIVITY_OVERFLOW_BODY]", lot, size);
				break;

			case 1:
				for (size_t i = 0; i < size; i++) {
					GameMessages::DropClientLoot lootMsg{};
					lootMsg.target = m_Parent->GetObjectID();
					lootMsg.ownerID = m_Parent->GetObjectID();
					lootMsg.sourceID = m_Parent->GetObjectID();
					lootMsg.item = lot;
					lootMsg.count = 1;
					lootMsg.spawnPos = m_Parent->GetPosition();
					Loot::DropItem(*m_Parent, lootMsg);
				}

				break;

			default:
				break;
			}

			continue;
		}
		auto* item = new Item(lot, inventory, slot, size, {}, parent, showFlyingLoot, isModMoveAndEquip, subKey, false, lootSourceType, metrics);

		isModMoveAndEquip = false;
	}

	if (missions != nullptr && !IsTransferInventory(inventoryType)) {
		missions->Progress(eMissionTaskType::GATHER, lot, LWOOBJID_EMPTY, "", count - outOfSpace, IsTransferInventory(inventorySourceType));
	}
}

ReceivedItem InventoryComponent::ReceiveItem(const LWOOBJID id, const LOT lot, const uint32_t count, eLootSourceType lootSourceType, const LwoNameValue& config, const LWOOBJID subKey, const bool bound, const ReceiveItemOptions& options) {
	if (count == 0 || !Inventory::IsValidItem(lot)) return {};

	const auto inventoryType = options.inventory != INVALID ? options.inventory : Inventory::FindInventoryTypeForLot(lot);
	auto* inventory = GetInventory(inventoryType);
	if (!inventory) return {};

	const bool unique = !config.values.empty() || subKey != LWOOBJID_EMPTY || bound || IsUniqueLot(lot);
	const bool keepId = id != LWOOBJID_EMPTY && FindItemById(id) == nullptr && (unique || inventory->FindItemByLot(lot) == nullptr);
	int32_t slot = -1;
	if (keepId) slot = options.preferredSlot != -1 && inventory->IsSlotEmpty(options.preferredSlot) ? options.preferredSlot : inventory->FindEmptySlot();
	if (slot != -1) {
		auto* item = new Item(id, lot, inventory, slot, count, bound || Inventory::FindItemComponent(lot).isBOP, config, LWOOBJID_EMPTY, subKey, lootSourceType);
		GameMessages::AddItemToInventoryClientSync addItem;
		addItem.target = m_Parent->GetObjectID();
		addItem.SetItem(*item);
		addItem.AddMetrics(options.metrics);
		addItem.eLootTypeSource = lootSourceType;
		addItem.iSubkey = subKey;
		addItem.itemCount = static_cast<int>(count);
		addItem.newObjID = id;
		addItem.showFlyingLoot = options.showFlyingLoot && !options.equip;
		addItem.SendToClient(m_Parent->GetSystemAddress());
		if (auto* characterComponent = m_Parent->GetComponent<CharacterComponent>()) characterComponent->TrackItemsAdded(inventoryType, count);
		EconomyLedger::RecordItems(m_Parent, lot, count, static_cast<uint32_t>(lootSourceType));
		Contraband::OnItemAdded(m_Parent, lot, count, lootSourceType, options.sourceInventory);
		if (options.equip) {
			item->Equip();
			Game::entityManager->SerializeEntity(m_Parent);
		}

		auto* missions = m_Parent->GetComponent<MissionComponent>();
		if (missions && !IsTransferInventory(inventoryType)) missions->Progress(eMissionTaskType::GATHER, lot, LWOOBJID_EMPTY, "", count, IsTransferInventory(options.sourceInventory));
		return { id, false };
	}

	// Merge (or add a new stack) the normal way, then see which stack took the items
	std::map<LWOOBJID, uint32_t> before;
	for (const auto& [itemId, item] : inventory->GetItems()) {
		if (item->GetLot() == lot) before[itemId] = item->GetCount();
	}
	AddItem(lot, count, lootSourceType, inventoryType, config, LWOOBJID_EMPTY, options.showFlyingLoot, options.equip, subKey, options.sourceInventory, 0, bound, options.preferredSlot, options.metrics);

	LWOOBJID receivedBy = LWOOBJID_EMPTY;
	int64_t largestGain = 0;
	for (const auto& [itemId, item] : inventory->GetItems()) {
		if (item->GetLot() != lot) continue;
		const auto previous = before.find(itemId);
		const int64_t gain = static_cast<int64_t>(item->GetCount()) - (previous == before.end() ? 0 : previous->second);
		if (gain > largestGain) {
			largestGain = gain;
			receivedBy = itemId;
		}
	}
	return { receivedBy, before.contains(receivedBy) };
}

bool InventoryComponent::IsUniqueLot(const LOT lot) {
	const auto& info = Inventory::FindItemComponent(lot);
	const bool isBrick = Inventory::FindInventoryTypeForLot(lot) == eInventoryType::BRICKS || (info.stackSize == 0 && info.itemType == 1);
	return !isBrick && info.stackSize <= 1;
}

bool InventoryComponent::RemoveItem(const LOT lot, const uint32_t count, eInventoryType inventoryType, const bool ignoreBound, const bool silent, const ItemRemovalSource& removalSource) {
	if (count == 0) {
		LOG("Attempted to remove 0 of item (%i) from the inventory!", lot);
		return false;
	}
	if (inventoryType != eInventoryType::ALL) {
		if (inventoryType == INVALID) inventoryType = Inventory::FindInventoryTypeForLot(lot);
		auto* inventory = GetInventory(inventoryType);
		if (!inventory) return false;

		auto left = std::min<uint32_t>(count, inventory->GetLotCount(lot));
		if (left != count) return false;

		while (left > 0) {
			auto* item = FindItemByLot(lot, inventoryType, false, ignoreBound);
			if (!item) break;
			const auto delta = std::min<uint32_t>(left, item->GetCount());
			item->SetCount(item->GetCount() - delta, silent, true, true, eLootSourceType::NONE, {}, removalSource);
			left -= delta;
		}
		return true;
	} else {
		auto left = count;
		for (const auto& inventory : m_Inventories | std::views::values) {
			while (left > 0 && inventory->GetLotCount(lot) > 0) {
				auto* item = inventory->FindItemByLot(lot, false, ignoreBound);
				if (!item) break;
				const auto delta = std::min<uint32_t>(item->GetCount(), left);
				item->SetCount(item->GetCount() - delta, silent, true, true, eLootSourceType::NONE, {}, removalSource);
				left -= delta;
			}
		}
		return left == 0;
	}
}

void InventoryComponent::MoveTempModelsToModels() {
	auto* const inventory = GetInventory(TEMP_MODELS);

	std::vector<Item*> items;

	for (const auto& pair : inventory->GetItems()) {
		items.push_back(pair.second);
	}

	for (auto* item : items) {
		MoveItemToInventory(item, eInventoryType::MODELS, item->GetCount(), false, false);
	}
}

void InventoryComponent::MoveItemToInventory(Item* item, const eInventoryType inventory, const uint32_t count, const bool showFlyingLot, bool isModMoveAndEquip, const bool ignoreEquipped, const int32_t preferredSlot) {
	if (item == nullptr) {
		return;
	}

	auto* origin = item->GetInventory();

	const auto lot = item->GetLot();

	const auto subkey = item->GetSubKey();

	// Moving between a player's own inventories neither creates nor destroys anything, except for the vendor's
	// buyback inventory: selling takes the item out of the game until it is bought back
	EconomyLedger::ScopedItemTransfer moving;
	const auto originType = origin->GetType();
	uint32_t moved = 0;

	// Each move gives the items a new object id in the other inventory (as upstream, and as live did), so the ledger
	// records it for item traces: the old id, the stack that took the items and whether that stack was already there
	auto* character = m_Parent->GetCharacter();
	const auto zone = Game::server ? Game::server->GetZoneID() : 0;
	const auto recordMove = [&](const LWOOBJID oldId, const ReceivedItem& received, const uint32_t moveCount) {
		if (!character || received.id == LWOOBJID_EMPTY || received.id == oldId) return;
		EconomyLedger::RecordTransfer({ .method = IEconomyLedger::eTransferMethod::INVENTORY_MOVE, .itemId = oldId, .newItemId = received.id,
			.lot = lot, .count = moveCount, .fromCharacter = character->GetID(), .toCharacter = character->GetID(), .zone = zone,
			.merged = received.merged });
	};
	const ReceiveItemOptions moveOptions{ .inventory = inventory, .showFlyingLoot = showFlyingLot, .preferredSlot = preferredSlot, .sourceInventory = originType };

	// Items move the way upstream moves them (a new object in the other inventory); only the ledger bookkeeping is added
	if (subkey == LWOOBJID_EMPTY && item->GetConfig().values.empty() && (!item->GetBound() || (item->GetBound() && item->GetInfo().isBOP))) {
		auto left = std::min<uint32_t>(count, origin->GetLotCount(lot));
		moved = left;

		while (left > 0) {
			if (item == nullptr) {
				item = origin->FindItemByLot(lot, false);

				if (item == nullptr) {
					break;
				}
			}

			const auto delta = std::min<uint32_t>(item->GetCount(), left);

			left -= delta;

			auto options = moveOptions;
			options.equip = isModMoveAndEquip;
			const auto oldId = item->GetId();
			const auto received = ReceiveItem(LWOOBJID_EMPTY, lot, delta, eLootSourceType::NONE, {}, LWOOBJID_EMPTY, false, options);

			item->SetCount(item->GetCount() - delta, false, false);
			recordMove(oldId, received, delta);

			isModMoveAndEquip = false;
		}
	} else {
		const auto config = item->GetConfig();

		const auto delta = std::min<uint32_t>(item->GetCount(), count);
		moved = delta;

		auto options = moveOptions;
		options.equip = isModMoveAndEquip;
		const auto oldId = item->GetId();
		const auto received = ReceiveItem(LWOOBJID_EMPTY, lot, delta, eLootSourceType::NONE, config, subkey, item->GetBound(), options);

		item->SetCount(item->GetCount() - delta, false, false);
		recordMove(oldId, received, delta);
	}

	if (inventory == eInventoryType::VENDOR_BUYBACK && originType != eInventoryType::VENDOR_BUYBACK) {
		EconomyLedger::RecordItemsUnsuppressed(m_Parent, lot, -static_cast<int64_t>(moved), static_cast<uint32_t>(eLootSourceType::VENDOR));
	} else if (originType == eInventoryType::VENDOR_BUYBACK && inventory != eInventoryType::VENDOR_BUYBACK) {
		EconomyLedger::RecordItemsUnsuppressed(m_Parent, lot, moved, static_cast<uint32_t>(eLootSourceType::VENDOR));
	}

	auto* missionComponent = m_Parent->GetComponent<MissionComponent>();

	if (missionComponent != nullptr) {
		if (IsTransferInventory(inventory)) {
			missionComponent->Progress(eMissionTaskType::GATHER, lot, LWOOBJID_EMPTY, "", -static_cast<int32_t>(count));
		}
	}
}

Item* InventoryComponent::FindItemById(const LWOOBJID id) const {
	for (const auto& inventory : m_Inventories) {
		auto* item = inventory.second->FindItemById(id);

		if (item != nullptr) {
			return item;
		}
	}

	return nullptr;
}

Item* InventoryComponent::FindItemByLot(const LOT lot, eInventoryType inventoryType, const bool ignoreEquipped, const bool ignoreBound) {
	if (inventoryType == INVALID) {
		inventoryType = Inventory::FindInventoryTypeForLot(lot);
	}

	auto* inventory = GetInventory(inventoryType);

	return inventory->FindItemByLot(lot, ignoreEquipped, ignoreBound);
}

Item* InventoryComponent::FindItemBySubKey(LWOOBJID id, eInventoryType inventoryType) {
	if (inventoryType == INVALID) {
		for (const auto& inventory : m_Inventories) {
			auto* item = inventory.second->FindItemBySubKey(id);

			if (item != nullptr) {
				return item;
			}
		}

		return nullptr;
	} else {
		return GetInventory(inventoryType)->FindItemBySubKey(id);
	}
}

bool InventoryComponent::HasSpaceForLoot(const Loot::Return& loot) {
	std::unordered_map<eInventoryType, int32_t> spaceOffset{};

	uint32_t slotsNeeded = 0;

	for (const auto& pair : loot) {
		const auto inventoryType = Inventory::FindInventoryTypeForLot(pair.first);

		if (inventoryType == BRICKS) {
			continue;
		}

		auto* inventory = GetInventory(inventoryType);

		if (inventory == nullptr) {
			return false;
		}

		const auto info = Inventory::FindItemComponent(pair.first);

		auto stack = static_cast<uint32_t>(info.stackSize);

		auto left = pair.second;

		auto* partial = inventory->FindItemByLot(pair.first);

		if (partial != nullptr && partial->GetCount() < stack) {
			left -= stack - partial->GetCount();
		}

		auto requiredSlots = std::ceil(static_cast<double>(left) / stack);

		const auto& offsetIter = spaceOffset.find(inventoryType);

		auto freeSpace = inventory->GetEmptySlots() - (offsetIter == spaceOffset.end() ? 0 : offsetIter->second);

		if (requiredSlots > freeSpace) {
			slotsNeeded += requiredSlots - freeSpace;
		}

		spaceOffset[inventoryType] = offsetIter == spaceOffset.end() ? requiredSlots : offsetIter->second + requiredSlots;
	}

	if (slotsNeeded > 0) {
		GameMessages::NotifyNotEnoughInvSpace notEnoughSpace;
		notEnoughSpace.target = m_Parent->GetObjectID();
		notEnoughSpace.freeSlotsNeeded = slotsNeeded;
		notEnoughSpace.inventoryType = ITEMS;
		notEnoughSpace.Send(m_Parent->GetSystemAddress());

		return false;
	}

	return true;
}

bool InventoryComponent::CanAddItems(const std::vector<std::pair<LOT, uint32_t>>& items, const std::vector<std::pair<LOT, uint32_t>>& itemsToTurnIn,
	const std::map<eInventoryType, uint32_t>& sizeIncrease) const {
	// A copy of the inventories: per inventory its items in ID order (new ones last, as the client's new IDs)
	struct SimItem {
		LOT lot;
		uint32_t count;
		uint32_t slot;
		LWOOBJID subKey;
	};
	std::map<eInventoryType, std::vector<SimItem>> inventories;
	std::map<eInventoryType, uint32_t> sizes;
	for (const auto& [type, inventory] : m_Inventories) {
		if (!inventory) continue;
		auto& simItems = inventories[type];
		for (const auto& [id, item] : inventory->GetItems()) {
			if (item) simItems.push_back({ item->GetLot(), item->GetCount(), item->GetSlot(), item->GetSubKey() });
		}
		sizes[type] = inventory->GetSize();
	}
	for (const auto& [type, increase] : sizeIncrease) sizes[type] += increase;

	// Turned in items leave first; an item of 1 settles the whole count, as the client
	for (auto [lot, count] : itemsToTurnIn) {
		for (auto& [type, simItems] : inventories) {
			for (auto it = simItems.begin(); count != 0 && it != simItems.end();) {
				if (it->lot != lot) {
					++it;
					continue;
				}
				if (it->count < 2) {
					it = simItems.erase(it);
					count = 0;
					continue;
				}
				const auto taken = std::min(count, it->count);
				it->count -= taken;
				count -= taken;
				it = it->count == 0 ? simItems.erase(it) : it + 1;
			}
			if (count == 0) break;
		}
	}

	// LWOInventoryComponent_Common::GetInvItemCount over every inventory
	const auto heldCount = [this](const LOT lot, const std::optional<eInventoryType> only) {
		uint32_t total = 0;
		for (const auto& [type, inventory] : m_Inventories) {
			if (!inventory || (only && type != *only)) continue;
			for (const auto& [id, item] : inventory->GetItems()) {
				if (item && item->GetLot() == lot) total += item->GetCount();
			}
		}
		return total;
	};

	for (const auto& [lot, wanted] : items) {
		const auto type = Inventory::FindInventoryTypeForLot(lot);
		// An inventory the server has not made yet is empty (the client refuses one it does not have, but has every
		// one the server sent)
		if (!inventories.contains(type)) sizes[type] += GetDefaultInventorySize(type);
		auto& simItems = inventories[type];

		const auto& info = Inventory::FindItemComponent(lot);
		// LookupItemInfo: a stack size of 0 is no limit
		const uint32_t stack = info.stackSize == 0 ? std::numeric_limits<uint32_t>::max() : info.stackSize;
		auto left = wanted;
		if (info.isUnique) {
			if (heldCount(lot, std::nullopt) != heldCount(lot, eInventoryType::VENDOR_BUYBACK)) return false; // UniqueItemStillExistsInAnInventory
			left = 1;
		}

		for (auto& simItem : simItems) {
			if (left == 0) break;
			if (simItem.lot != lot || simItem.subKey != LWOOBJID_EMPTY || simItem.count >= stack) continue;
			const auto added = std::min(left, stack - simItem.count);
			simItem.count += added;
			left -= added;
		}

		if (left == 0) continue;
		std::set<uint32_t> takenSlots;
		for (const auto& simItem : simItems) takenSlots.insert(simItem.slot);
		const auto size = sizes[type];
		while (left != 0) {
			if (takenSlots.size() >= size) return false; // TargetInventoryOutOfRoom
			uint32_t slot = 0;
			while (slot < size && takenSlots.contains(slot)) slot++;
			if (slot >= size) return false; // items sit beyond the size; the client would look for a slot forever
			takenSlots.insert(slot);
			const auto added = std::min(left, stack);
			left -= added;
			simItems.push_back({ lot, added, slot, LWOOBJID_EMPTY });
		}
	}

	return true;
}

namespace {
	/**
	 * Cars and rockets built before builds were recorded have no subkey, so the client has no blueprint id to ask for
	 * their icon with. Give such an item what a new build gets (ModularBuildFinish): a persistent id as its subkey and a
	 * ugc_modular_build row with its modules. The next save keeps the subkey. Main thread (character load).
	 */
	void AssignModularBuildId(Item& item, Entity* owner) {
		if (item.GetSubKey() != LWOOBJID_EMPTY || !CDClientManager::GetTable<CDModularBuildComponentTable>()->IsCreatedLot(item.GetLot())) return;
		const auto& config = item.GetConfig();
		const auto modules = config.find(u"assemblyPartLOTs");
		if (modules == config.values.end() || !modules->second) return;
		const auto modulesText = modules->second->GetValueAsString();
		if (modulesText.empty()) return;
		auto* character = owner ? owner->GetCharacter() : nullptr;
		if (!character) return;
		const auto id = ObjectIDManager::GetPersistentID();
		Database::Get()->InsertUgcBuild(modulesText, id, character->GetID());
		item.SetSubKey(id);
		LOG("Gave the %i build %llu (made before builds were recorded) the build id %llu", item.GetLot(), item.GetId(), id);
	}
}

void InventoryComponent::LoadXml(const tinyxml2::XMLDocument& document) {
	Profiler::Scope profile("InventoryComponent::LoadXml");

	auto* inventoryElement = document.FirstChildElement("obj")->FirstChildElement("inv");

	if (inventoryElement == nullptr) {
		LOG("Failed to find 'inv' xml element!");

		return;
	}

	auto* bags = inventoryElement->FirstChildElement("bag");

	if (bags == nullptr) {
		LOG("Failed to find 'bags' xml element!");

		return;
	}

	auto* const groups = inventoryElement->FirstChildElement("grps");
	if (groups) {
		LoadGroupXml(*groups);
	}

	m_Consumable = inventoryElement->IntAttribute("csl", LOT_NULL);

	auto* bag = bags->FirstChildElement();

	while (bag != nullptr) {
		// What a fresh bag has: the items type and that type's default size
		unsigned int type = static_cast<unsigned int>(eInventoryType::ITEMS);
		bag->QueryAttribute("t", &type);
		unsigned int size = GetDefaultInventorySize(static_cast<eInventoryType>(type));
		bag->QueryAttribute("m", &size);

		auto* inventory = GetInventory(static_cast<eInventoryType>(type));

		inventory->SetSize(size);

		bag = bag->NextSiblingElement();
	}

	auto* items = inventoryElement->FirstChildElement("items");

	if (items == nullptr) {
		LOG("Failed to find 'items' xml element!");

		return;
	}

	bag = items->FirstChildElement();

	while (bag != nullptr) {
		unsigned int type = static_cast<unsigned int>(eInventoryType::ITEMS);

		bag->QueryAttribute("t", &type);

		// A build in progress does not survive a reload: what was in the BBB inventories is back in MODELS and BRICKS
		const auto savedType = type;
		type = BrickByBrick::InventoryToLoadInto(type);
		auto* inventory = GetInventory(static_cast<eInventoryType>(type));

		if (inventory == nullptr) {
			LOG("Failed to find inventory (%i)!", type);

			return;
		}

		auto* itemElement = bag->FirstChildElement();

		while (itemElement != nullptr) {
			// What a fresh item has when the save does not say: no id, no LOT,
			// not equipped, slot 0, a count of 1 and not bound
			LWOOBJID id = LWOOBJID_EMPTY;
			LOT lot = LOT_NULL;
			bool equipped = false;
			unsigned int slot = 0;
			unsigned int count = 1;
			bool bound = false;
			LWOOBJID subKey = LWOOBJID_EMPTY;

			itemElement->QueryAttribute("id", &id);
			itemElement->QueryAttribute("l", &lot);
			itemElement->QueryAttribute("eq", &equipped);
			itemElement->QueryAttribute("s", &slot);
			itemElement->QueryAttribute("c", &count);
			itemElement->QueryAttribute("b", &bound);
			itemElement->QueryAttribute("sk", &subKey);

			// Begin custom xml
			auto parent = LWOOBJID_EMPTY;

			itemElement->QueryAttribute("parent", &parent);
			// End custom xml

			if (savedType != type && !inventory->IsSlotEmpty(slot)) {
				const auto freeSlot = inventory->FindEmptySlot();
				if (freeSlot == -1) inventory->SetSize(inventory->GetSize() + 1);
				slot = freeSlot != -1 ? freeSlot : inventory->FindEmptySlot();
			}

			auto* item = new Item(id, lot, inventory, slot, count, bound, {}, parent, subKey);

			item->LoadConfigXml(*itemElement);
			AssignModularBuildId(*item, m_Parent);

			if (equipped) {
				const auto info = Inventory::FindItemComponent(lot);

				UpdateSlot(info.equipLocation, ToEquippedItem(*item, false));

				AddItemSkills(item->GetLot());
			}

			itemElement = itemElement->NextSiblingElement();
		}

		bag = bag->NextSiblingElement();
	}

	for (const auto inventory : m_Inventories) {
		const auto itemCount = inventory.second->GetItems().size();

		if (inventory.second->GetSize() < itemCount) {
			inventory.second->SetSize(itemCount);
		}
	}
}

void InventoryComponent::WriteSaveData(tinyxml2::XMLDocument& document) {
	auto* inventoryElement = document.FirstChildElement("obj")->FirstChildElement("inv");

	if (inventoryElement == nullptr) {
		LOG("Failed to find 'inv' xml element!");

		return;
	}

	std::vector<Inventory*> inventoriesToSave;

	// Need to prevent some transfer inventories from being saved
	for (const auto& pair : this->m_Inventories) {
		auto* inventory = pair.second;

		// MODELS_IN_BBB is saved so a model open in brick by brick building survives a disconnect or a crash; it loads
		// back into MODELS (BrickByBrick::InventoryToLoadInto)
		static const auto EXCLUDED_INVENTORIES = { VENDOR_BUYBACK, ITEM_SETS };
		if (std::ranges::find(EXCLUDED_INVENTORIES, inventory->GetType()) != EXCLUDED_INVENTORIES.end()) {
			continue;
		}

		inventoriesToSave.push_back(inventory);
	}

	inventoryElement->SetAttribute("csl", m_Consumable);

	auto* bags = inventoryElement->FirstChildElement("bag");

	if (bags == nullptr) {
		LOG("Failed to find 'bags' xml element!");

		return;
	}

	bags->DeleteChildren();

	for (const auto* inventory : inventoriesToSave) {
		auto* bag = document.NewElement("b");

		bag->SetAttribute("t", inventory->GetType());
		bag->SetAttribute("m", static_cast<unsigned int>(inventory->GetSize()));

		bags->LinkEndChild(bag);
	}

	auto* groups = inventoryElement->FirstChildElement("grps");
	if (groups) {
		groups->DeleteChildren();
	} else {
		groups = inventoryElement->InsertNewChildElement("grps");
	}

	UpdateGroupXml(*groups);

	auto* items = inventoryElement->FirstChildElement("items");

	if (items == nullptr) {
		LOG("Failed to find 'items' xml element!");

		return;
	}

	items->DeleteChildren();
	// As live wrote it (225 of 226 captured charxmls): LWOInventoryComponent_Common::LoadFromSaveData then
	// doesn't add the inventory component's template items to a loaded character
	items->SetAttribute("nn", 1);

	// Saved while the equipped items are pushed (build mode, possibly carrying a model): the character's equipment is
	// the pushed state, which PopEquippedItems puts back, not the temporary items equipped since.
	const auto& savedEquipment = m_HasPushed ? m_Pushed : m_Equipped;
	const auto isSavedEquipped = [&savedEquipment](const LWOOBJID id) {
		return std::ranges::any_of(savedEquipment, [id](const auto& slot) { return slot.second.id == id; });
	};

	for (auto* inventory : inventoriesToSave) {
		if (inventory->GetSize() == 0) {
			continue;
		}

		auto* bagElement = document.NewElement("in");

		bagElement->SetAttribute("t", inventory->GetType());

		for (const auto& pair : inventory->GetItems()) {
			auto* item = pair.second;

			auto* itemElement = document.NewElement("i");

			itemElement->SetAttribute("l", item->GetLot());
			itemElement->SetAttribute("id", item->GetId());
			itemElement->SetAttribute("s", static_cast<unsigned int>(item->GetSlot()));
			itemElement->SetAttribute("c", static_cast<unsigned int>(item->GetCount()));
			itemElement->SetAttribute("b", item->GetBound());
			itemElement->SetAttribute("eq", isSavedEquipped(item->GetId()));
			itemElement->SetAttribute("sk", item->GetSubKey());

			// Begin custom xml
			itemElement->SetAttribute("parent", item->GetParent());
			// End custom xml

			item->SaveConfigXml(*itemElement);

			bagElement->LinkEndChild(itemElement);
		}

		items->LinkEndChild(bagElement);
	}
}

void InventoryComponent::Serialize(RakNet::BitStream& outBitStream, const bool bIsInitialUpdate) {
	if (bIsInitialUpdate || m_Dirty) {
		outBitStream.Write(true);

		outBitStream.Write<uint32_t>(m_Equipped.size());

		for (const auto& pair : m_Equipped) {
			const auto item = pair.second;

			outBitStream.Write(item.id);
			outBitStream.Write(item.lot);

			outBitStream.Write0();

			outBitStream.Write(item.count > 0);
			if (item.count > 0) outBitStream.Write(item.count);

			outBitStream.Write(item.slot != 0);
			if (item.slot != 0) outBitStream.Write<uint16_t>(item.slot);

			// Live left the inventory out for ITEMS and wrote it for the rest (TempEquip, Model).
			outBitStream.Write(item.inventoryType != ITEMS);
			if (item.inventoryType != ITEMS) outBitStream.Write<uint32_t>(item.inventoryType);

			bool flag = !item.config.values.empty();
			outBitStream.Write(flag);
			if (flag) {
				RakNet::BitStream ldfStream;
				ldfStream.Write<int32_t>(item.config.values.size()); // Key count
				for (const auto& data : item.config.values | std::views::values) {
					if (data->GetKey() == u"assemblyPartLOTs") {
						std::string newRocketStr = data->GetValueAsString() + ";";
						GeneralUtils::ReplaceInString(newRocketStr, "+", ";");
						LDFData<std::u16string> ldf_data(u"assemblyPartLOTs", GeneralUtils::ASCIIToUTF16(newRocketStr));
						ldf_data.WriteToPacket(ldfStream);
					} else {
						data->WriteToPacket(ldfStream);
					}
				}
				outBitStream.Write(ldfStream.GetNumberOfBytesUsed() + 1);
				outBitStream.Write<uint8_t>(0); // Don't compress
				outBitStream.Write(ldfStream);
			}

			outBitStream.Write(item.bound);
		}

		// A construction goes to one client; the players already watching still need a waiting equipment change
		if (!bIsInitialUpdate) m_Dirty = false;
	} else {
		outBitStream.Write(false);
	}

	// Equipped model transforms: live wrote an empty list on every construction, and nothing afterwards.
	outBitStream.Write(bIsInitialUpdate);
	if (bIsInitialUpdate) outBitStream.Write<uint32_t>(0);
}

void InventoryComponent::Run(float deltaTime) {
	for (auto* set : m_Itemsets) {
		set->Update(deltaTime);
	}

	// Items removed during the last frame are no longer in use
	for (auto* const inventory : m_Inventories | std::views::values) {
		inventory->FreeRetiredItems();
	}
}

void InventoryComponent::UpdateSlot(const std::string& location, const EquippedItem& item, bool keepCurrent) {
	const auto index = m_Equipped.find(location);

	if (index != m_Equipped.end()) {
		if (keepCurrent) {
			m_Equipped.insert_or_assign(location + std::to_string(m_Equipped.size()), item);

			m_Dirty = true;

			return;
		}

		auto* old = FindItemById(index->second.id);

		if (old != nullptr) {
			UnEquipItem(old);
		}
	}

	m_Equipped.insert_or_assign(location, item);

	m_Dirty = true;
}

void InventoryComponent::UnEquipOtherHand(const Item& item) {
	const auto& location = item.GetInfo().equipLocation;
	const auto other = OtherHand(location);
	if (other.empty()) return;
	const auto slot = m_Equipped.find(other);
	if (slot == m_Equipped.end()) return;
	auto* const otherItem = FindItemById(slot->second.id);
	if (!otherItem) return;
	// A two-handed item takes both hands, whichever of the two it is
	if (item.GetInfo().isTwoHanded || otherItem->GetInfo().isTwoHanded) UnEquipItem(otherItem);
}

std::string InventoryComponent::OtherHand(const std::string& location) {
	if (location == "special_r") return "special_l";
	if (location == "special_l") return "special_r";
	return "";
}

void InventoryComponent::RemoveSlot(const std::string& location) {
	if (m_Equipped.find(location) == m_Equipped.end()) {
		return;
	}

	m_Equipped.erase(location);

	m_Dirty = true;
}

namespace {
	// An item object hears of its new world state first (the same message the clients get for the item)
	void SendWorldState(Entity& object, const eObjectWorldState state) {
		GameMessages::ChangeObjectWorldState change;
		change.target = object.GetObjectID();
		change.newState = state;
		GameMessages::NetGameMsgEvent<GameMessages::ChangeObjectWorldState> event(change);
		object.HandleMsg(event);
	}
}

void InventoryComponent::EquipItem(Item* item, const bool skipChecks) {
	if (!Inventory::IsValidItem(item->GetLot())) return;

	// A pet's item is summoned, not equipped
	const auto* const petControl = m_Parent->GetComponent<PetControlComponent>();
	// Temp items should be equippable but other transfer items shouldn't be (for example the instruments in RB)
	if (item->IsEquipped()
		|| (item->GetInventory()->GetType() != TEMP_ITEMS && IsTransferInventory(item->GetInventory()->GetType()))
		|| (petControl && petControl->IsPet(item->GetSubKey()))) {
		return;
	}

	auto* character = m_Parent->GetCharacter();

	if (character != nullptr && !skipChecks) {
		// Hacky proximity rocket
		if (item->GetLot() == 6416) {
			const auto rocketLauchPads = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::ROCKET_LAUNCH);

			const auto position = m_Parent->GetPosition();

			for (auto* launchPad : rocketLauchPads) {
				if (!launchPad) continue;

				auto prereq = launchPad->GetVarAsString(u"rocketLaunchPreCondition");
				if (!prereq.empty()) {
					PreconditionExpression expression(prereq);
					if (!expression.Check(m_Parent)) continue;
				}

				if (Vector3::DistanceSquared(launchPad->GetPosition(), position) > 13 * 13) continue;

				auto* characterComponent = m_Parent->GetComponent<CharacterComponent>();

				if (characterComponent != nullptr) characterComponent->SetLastRocketItemID(item->GetId());

				launchPad->OnUse(m_Parent);

				break;
			}

			return;
		} else if (item->GetLot() == 8092) {
			// Trying to equip a car
			const auto proximityObjects = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::PROXIMITY_MONITOR);

			// look for car instancers and check if we are in its setup range
			for (auto* const entity : proximityObjects) {
				if (!entity) continue;

				auto* proximityMonitorComponent = entity->GetComponent<ProximityMonitorComponent>();
				if (!proximityMonitorComponent) continue;

				if (proximityMonitorComponent->IsInProximity("Interaction_Distance", m_Parent->GetObjectID())) {
					// in the range of a car instancer
					entity->OnUse(m_Parent);
					GameMessages::UseItemOnClient itemMsg;
					itemMsg.target = entity->GetObjectID();
					itemMsg.itemLOT = item->GetLot();
					itemMsg.itemToUse = item->GetId();
					itemMsg.playerId = m_Parent->GetObjectID();
					itemMsg.Send(m_Parent->GetSystemAddress());
					break;
				}
			}
			return;
		}

		const auto building = PropertyEditorComponent::InBuildMode(m_Parent);

		const auto type = static_cast<eItemType>(item->GetInfo().itemType);


		if (!building && (item->GetLot() == 6086 || type == eItemType::LOOT_MODEL || type == eItemType::VEHICLE)) return;

		if (type != eItemType::LOOT_MODEL && type != eItemType::MODEL) {
			// A bound item is checked in its own context (LWOItemComponent, IsItemEquippable): the requirements that
			// are not for it, the level ones, no longer count once the item is the player's
			const auto context = item->GetBound() ? PreconditionContext::BoundItem : PreconditionContext::None;
			if (!item->GetPreconditionExpression()->Check(m_Parent, context)) {
				return;
			}
		}
	}

	const auto lot = item->GetLot();

	// The item's object hears of it first (EquipItem), and last (ItemEquipped)
	auto* const object = LoadItemObject(*item);
	if (object) {
		SendWorldState(*object, eObjectWorldState::ATTACHED);
		GameMessages::EquipItem equip;
		equip.target = object->GetObjectID();
		object->HandleMsg(equip);
	}
	const auto slot = m_Equipped.find(item->GetInfo().equipLocation);
	const auto replaced = slot != m_Equipped.end() ? slot->second.id : LWOOBJID_EMPTY;

	CheckItemSet(lot);

	for (auto* set : m_Itemsets) {
		set->OnEquip(lot);
	}

	if (item->GetInfo().isBOE) item->SetBound(true);

	// Live: the item is attached (and its effect played) first, then the item it replaces is unequipped, then the
	// skills change and the item's proxies are added
	SendEquipState(*item, true);

	UpdateSlot(item->GetInfo().equipLocation, ToEquippedItem(*item, true));
	UnEquipOtherHand(*item);

	ApplyBuff(item);

	AddItemSkills(item->GetLot());

	GenerateProxies(item);

	if (object) {
		GameMessages::ItemEquipped itemEquipped;
		itemEquipped.target = object->GetObjectID();
		itemEquipped.bIsEquipped = true;
		itemEquipped.playerID = m_Parent->GetObjectID();
		itemEquipped.otherObjectID = replaced;
		object->HandleMsg(itemEquipped);
	}

	Game::entityManager->SerializeEntity(m_Parent);
}

void InventoryComponent::UnEquipItem(Item* item) {
	if (!item->IsEquipped()) {
		return;
	}

	const auto lot = item->GetLot();

	if (!Inventory::IsValidItem(lot)) {
		return;
	}

	auto* const object = LoadItemObject(*item);
	if (object) {
		SendWorldState(*object, eObjectWorldState::INVENTORY);
		GameMessages::UnEquipItem unequip;
		unequip.target = object->GetObjectID();
		object->HandleMsg(unequip);
	}

	CheckItemSet(lot);

	for (auto* set : m_Itemsets) {
		set->OnUnEquip(lot);
	}

	// Taken out of its slot first, so its proxies (purged below) don't unequip it again
	RemoveSlot(item->GetInfo().equipLocation);

	// Live: back to the inventory (and its effect), its proxies taken away, its equip skills uncast, then its skill
	// removed
	SendEquipState(*item, false);

	PurgeProxies(item);

	SendUncastEquipSkills(*item);

	RemoveBuff(item);

	RemoveItemSkills(item->GetLot());

	if (object) {
		QueueItemObjectDelete(object->GetObjectID());
		GameMessages::ItemEquipped itemEquipped;
		itemEquipped.target = object->GetObjectID();
		itemEquipped.bIsEquipped = false;
		itemEquipped.playerID = m_Parent->GetObjectID();
		object->HandleMsg(itemEquipped);
	}

	Game::entityManager->SerializeEntity(m_Parent);

	// Trigger property event
	if (PropertyManagementComponent::Instance() != nullptr && item->GetCount() > 0 && Inventory::FindInventoryTypeForLot(item->GetLot()) == MODELS) {
		PropertyManagementComponent::Instance()->GetParent()->OnZonePropertyModelRemovedWhileEquipped(m_Parent);
		Game::zoneManager->GetZoneControlObject()->OnZonePropertyModelRemovedWhileEquipped(m_Parent);
	}

	PurgeProxies(item);
}


bool InventoryComponent::NeedsItemObject(const LOT lot) {
	auto* const registry = CDClientManager::GetTable<CDComponentsRegistryTable>();
	for (const auto type : { eReplicaComponentType::SCRIPT, eReplicaComponentType::FACTION_TRIGGER, eReplicaComponentType::MODULE_ASSEMBLY, eReplicaComponentType::PROPERTY }) {
		if (registry->GetByIDAndType(lot, type, -1) > -1) return true;
	}
	return false;
}

Entity* InventoryComponent::GetItemObject(const LWOOBJID itemID) const {
	if (!m_ItemObjects.contains(itemID)) return nullptr;
	return Game::entityManager->GetEntity(itemID);
}

Entity* InventoryComponent::LoadItemObject(Item& item) {
	const auto itemID = item.GetId();
	if (auto* const existing = GetItemObject(itemID)) {
		m_ItemObjects[itemID] = ++m_ItemObjectGeneration; // a pending delete no longer applies
		return existing;
	}
	if (!NeedsItemObject(item.GetLot())) return nullptr;

	// The client's config for an item object: the item's own, its owner, where it is and its subkey
	EntityInfo info;
	info.lot = item.GetLot();
	info.pos = m_Parent->GetPosition();
	info.rot = m_Parent->GetRotation();
	info.settings = item.GetConfig();
	info.settings.Insert<LWOOBJID>(u"owner", m_Parent->GetObjectID());
	info.settings.Insert<bool>(u"equip", item.IsEquipped());
	info.settings.Insert<bool>(u"inInventory", true);
	info.settings.Insert<int32_t>(u"objectWorldState", static_cast<int32_t>(item.IsEquipped() ? eObjectWorldState::ATTACHED : eObjectWorldState::INVENTORY));
	if (item.GetSubKey() != LWOOBJID_EMPTY) info.settings.Insert<LWOOBJID>(u"subkey", item.GetSubKey());
	auto* const object = Game::entityManager->CreateEntity(info, nullptr, nullptr, false, itemID);
	if (!object) return nullptr;
	object->SetInventoryItemObject(true);
	object->SetOwnerOverride(m_Parent->GetObjectID());

	// The item set stat trigger scripts run in C++ (ItemSetPassiveAbility): their Lua would fire the set skills twice
	if (auto* const scriptComponent = object->GetComponent<ScriptComponent>()) {
		auto* const registry = CDClientManager::GetTable<CDComponentsRegistryTable>();
		const auto scriptID = registry->GetByIDAndType(item.GetLot(), eReplicaComponentType::SCRIPT, -1);
		if (scriptID > -1) {
			const auto& scriptName = CDClientManager::GetTable<CDScriptComponentTable>()->GetByID(scriptID).script_name;
			if (ItemSetPassiveAbility::GetStatTriggerForScript(scriptName)) scriptComponent->SetScript(CppScripts::GetInvalidScript());
		}
	}
	m_ItemObjects[itemID] = ++m_ItemObjectGeneration;
	return object;
}

void InventoryComponent::QueueItemObjectDelete(const LWOOBJID itemID) {
	const auto object = m_ItemObjects.find(itemID);
	if (object == m_ItemObjects.end()) return;
	auto* const entity = Game::entityManager->GetEntity(itemID);
	// Module assembly and property items keep theirs
	if (entity && (entity->HasComponent(eReplicaComponentType::MODULE_ASSEMBLY) || entity->HasComponent(eReplicaComponentType::PROPERTY))) return;
	const auto generation = object->second;
	m_Parent->AddCallbackTimer(ITEM_OBJECT_DELETE_DELAY, [this, itemID, generation]() {
		const auto pending = m_ItemObjects.find(itemID);
		if (pending == m_ItemObjects.end() || pending->second != generation) return;
		DestroyItemObject(itemID);
	});
}

void InventoryComponent::DestroyItemObject(const LWOOBJID itemID) {
	if (m_ItemObjects.erase(itemID) == 0 || !Game::entityManager) return;
	if (auto* const entity = Game::entityManager->GetEntity(itemID)) Game::entityManager->DestroyEntity(entity);
}

void InventoryComponent::StartEquippedItems() {
	const auto equipped = m_Equipped;
	for (const auto& equippedItem : equipped | std::views::values) {
		auto* const item = FindItemById(equippedItem.id);
		if (!item) continue;
		auto* const object = LoadItemObject(*item);
		if (!object) continue;
		SendWorldState(*object, eObjectWorldState::ATTACHED);
		GameMessages::EquipItem equip;
		equip.target = object->GetObjectID();
		equip.bImmediate = true;
		object->HandleMsg(equip);
		GameMessages::EquippedItemStartup startup;
		startup.target = object->GetObjectID();
		startup.playerID = m_Parent->GetObjectID();
		startup.itemID = item->GetId();
		object->HandleMsg(startup);
		GameMessages::ItemEquipped itemEquipped;
		itemEquipped.target = object->GetObjectID();
		itemEquipped.bIsEquipped = true;
		itemEquipped.playerID = m_Parent->GetObjectID();
		object->HandleMsg(itemEquipped);
	}
	m_InventoryReady = true;
}

void InventoryComponent::HandlePossession(Item* item) {
	auto* possessorComponent = m_Parent->GetComponent<PossessorComponent>();
	if (!possessorComponent) return;

	// Don't do anything if we are busy dismounting
	if (possessorComponent->GetIsDismounting()) return;

	auto* const mountControl = m_Parent->GetComponent<MountControlComponent>();
	if (!mountControl) return;

	// Check to see if we are already mounting something
	auto* currentlyPossessedEntity = Game::entityManager->GetEntity(possessorComponent->GetPossessable());
	auto currentlyPossessedItem = mountControl->GetMountInventoryID();

	if (currentlyPossessedItem) {
		if (currentlyPossessedEntity) possessorComponent->Dismount(currentlyPossessedEntity);
		return;
	}

	// The mount control keeps the mount item, and every client hears it
	mountControl->SetMountInventoryID(item->GetId(), true);

	// Create the mount entity
	EntityInfo info{};
	info.lot = item->GetLot();
	info.pos = m_Parent->GetPosition();
	info.rot = m_Parent->GetRotation();
	info.spawnerID = m_Parent->GetObjectID();

	auto* mount = Game::entityManager->CreateEntity(info, nullptr, m_Parent);

	auto* possessableComponent = mount->GetComponent<PossessableComponent>();
	if (possessableComponent) {
		possessableComponent->SetIsItemSpawned(true);
		possessableComponent->SetPossessor(m_Parent->GetObjectID());
	}

	auto* destroyableComponent = mount->GetComponent<DestroyableComponent>();
	if (destroyableComponent) destroyableComponent->SetIsImmune(true);

	Game::entityManager->ConstructEntity(mount);
	possessorComponent->Mount(mount);

	GameMessages::MarkInventoryItemAsActive markActive;
	markActive.target = m_Parent->GetObjectID();
	markActive.bActive = true;
	markActive.iType = eUnequippableActiveType::MOUNT;
	markActive.itemID = item->GetId();
	markActive.Send(m_Parent->GetSystemAddress());
}

void InventoryComponent::ApplyBuff(Item* item) const {
	const auto buffs = FindBuffs(item, true);

	for (const auto buff : buffs) {
		SkillComponent::HandleUnmanaged(buff, m_Parent->GetObjectID());
	}
}

// Uncasting the item's equip skills sends RemoveBuff (with bFromUnEquip) for the buffs they applied, see ApplyBuffBehavior::UnCast.
void InventoryComponent::RemoveBuff(Item* item) const {
	const auto buffs = FindBuffs(item, false);

	for (const auto buff : buffs) {
		SkillComponent::HandleUnCast(buff, m_Parent->GetObjectID());
	}
}

void InventoryComponent::PushEquippedItems() {
	m_Pushed = m_Equipped;
	m_HasPushed = true;

	m_Dirty = true;
}

void InventoryComponent::PopEquippedItems() {
	const auto current = m_Equipped;

	for (const auto& pair : current) {
		auto* const item = FindItemById(pair.second.id);

		if (item == nullptr) {
			continue;
		}

		item->UnEquip();
	}

	for (const auto& pair : m_Pushed) {
		auto* const item = FindItemById(pair.second.id);

		if (item == nullptr) {
			continue;
		}

		item->Equip();
	}

	m_Pushed.clear();
	m_HasPushed = false;

	auto destroyableComponent = m_Parent->GetComponent<DestroyableComponent>();

	// Reset stats to full
	if (destroyableComponent) {
		destroyableComponent->SetHealth(static_cast<int32_t>(destroyableComponent->GetMaxHealth()));
		destroyableComponent->SetArmor(static_cast<int32_t>(destroyableComponent->GetMaxArmor()));
		destroyableComponent->SetImagination(static_cast<int32_t>(destroyableComponent->GetMaxImagination()));
		Game::entityManager->SerializeEntity(m_Parent);
	}

	m_Dirty = true;
}


bool InventoryComponent::IsEquipped(const LOT lot) const {
	for (const auto& pair : m_Equipped) {
		if (pair.second.lot == lot) {
			return true;
		}
	}

	return false;
}

void InventoryComponent::CheckItemSet(const LOT lot) {
	// Check if the lot is in the item set cache
	if (std::find(m_ItemSetsChecked.begin(), m_ItemSetsChecked.end(), lot) != m_ItemSetsChecked.end()) {
		return;
	}

	const std::string lot_query = "%" + std::to_string(lot) + "%";

	auto query = CDClientDatabase::CreatePreppedStmt(
		"SELECT setID FROM ItemSets WHERE itemIDs LIKE ?;");
	query.bind(1, lot_query.c_str());

	auto result = query.execQuery();

	while (!result.eof()) {
		const auto id = result.getIntField("setID");

		bool found = false;

		// Check if we have the set already
		for (auto* itemset : m_Itemsets) {
			if (itemset->GetID() == id) {
				found = true;
				break;
			}
		}

		if (!found) {
			auto* set = new ItemSet(id, this);

			m_Itemsets.push_back(set);
		}

		result.nextRow();
	}

	m_ItemSetsChecked.push_back(lot);

	result.finalize();
}

void InventoryComponent::SetConsumable(LOT lot) {
	m_Consumable = lot;
}

LOT InventoryComponent::GetConsumable() const {
	return m_Consumable;
}

void InventoryComponent::AddItemSkills(const LOT lot) {
	const auto info = Inventory::FindItemComponent(lot);

	const auto slot = FindBehaviorSlot(info.equipLocation);

	if (slot == BehaviorSlot::Invalid) {
		return;
	}

	const auto skill = FindSkill(lot);

	SetSkill(slot, skill);
}

void InventoryComponent::FixInvisibleItems() {
	const auto numberItemsLoadedPerFrame = 12.0f;
	const auto callbackTime = 0.125f;
	const auto arbitaryInventorySize = 300.0f; // max in live + dlu is less than 300, seems like a good number.
	auto* const items = GetInventory(eInventoryType::ITEMS);
	if (!items) return;

	// Add an extra update to make sure the client can see all the items.
	const auto something = static_cast<int32_t>(std::ceil(items->GetItems().size() / arbitaryInventorySize)) + 1;
	LOG_DEBUG("Fixing invisible items with %i updates", something);

	for (int32_t i = 1; i < something + 1; i++) {
		// client loads 12 items every 1/8 seconds, we're adding a small hack to fix invisible inventory items due to closing the news screen too fast.
		m_Parent->AddCallbackTimer((arbitaryInventorySize / numberItemsLoadedPerFrame) * callbackTime * i, [this]() {
			GameMessages::UpdateInventoryUi updateUi;
			updateUi.target = m_Parent->GetObjectID();
			updateUi.SendToClient(m_Parent->GetSystemAddress());
			});
	}
}

void InventoryComponent::RemoveItemSkills(const LOT lot) {
	const auto info = Inventory::FindItemComponent(lot);

	const auto slot = FindBehaviorSlot(info.equipLocation);

	if (slot == BehaviorSlot::Invalid) {
		return;
	}

	const auto index = m_Skills.find(slot);

	if (index == m_Skills.end()) {
		return;
	}

	const auto skillId = FindSkill(lot);

	// Only act on this slot if it still holds the skill from this item.
	// Another item may have overwritten the slot since this one was equipped.
	if (index->second != skillId) {
		return;
	}

	m_Skills.erase(slot);

	// Find another slot that still holds this skillID (if any).
	const auto surviving = std::ranges::find_if(m_Skills, [skillId](const auto& pair) {
		return pair.second == skillId;
	});

	// The client stores one acquiredSkillsInfo entry per skillID, tagged with the slotID
	// it was originally added with. Always send RemoveSkill to clear that entry, then
	// re-add with the surviving slot so the client shows it in the correct place.
	GameMessages::RemoveSkill removeSkill;
	removeSkill.target = m_Parent->GetObjectID();
	removeSkill.skillID = skillId;
	removeSkill.SendToClient(m_Parent->GetSystemAddress());
	if (surviving != m_Skills.end()) {
		GameMessages::AddSkill addSkill;
		addSkill.target = m_Parent->GetObjectID();
		addSkill.skillID = skillId;
		addSkill.slotID = surviving->first;
		addSkill.SendToClient(m_Parent->GetSystemAddress());
	}

	if (slot == BehaviorSlot::Primary) {
		m_Skills.insert_or_assign(BehaviorSlot::Primary, 1);
		GameMessages::AddSkill addSkill;
		addSkill.target = m_Parent->GetObjectID();
		addSkill.skillID = 1;
		addSkill.slotID = BehaviorSlot::Primary;
		addSkill.SendToClient(m_Parent->GetSystemAddress());
	}
}

void InventoryComponent::TriggerPassiveAbility(PassiveAbilityTrigger trigger, Entity* target) {
	for (auto* set : m_Itemsets) {
		set->TriggerPassiveAbility(trigger, target);
	}
}

void InventoryComponent::TriggerSetStat(const SetTriggerStat stat, const int32_t value) {
	for (auto* set : m_Itemsets) {
		set->TriggerStat(stat, value);
	}
}

BehaviorSlot InventoryComponent::FindBehaviorSlot(const std::string& equipLocation) {
	// Skill slot is determined by equipLocation, not itemType.
	// Mapping confirmed against live captures and client data (issue #1339).
	if (equipLocation == "special_r") return BehaviorSlot::Primary;
	if (equipLocation == "hair")      return BehaviorSlot::Head;
	if (equipLocation == "special_l") return BehaviorSlot::Offhand;
	if (equipLocation == "clavicle")  return BehaviorSlot::Neck;
	return BehaviorSlot::Invalid;
}


bool InventoryComponent::IsTransferInventory(eInventoryType type, bool includeVault) {
	return type == VENDOR_BUYBACK || (includeVault && (type == VAULT_ITEMS || type == VAULT_MODELS)) || type == TEMP_ITEMS || type == TEMP_MODELS || type == MODELS_IN_BBB || type == BRICKS_IN_BBB;
}

uint32_t InventoryComponent::FindSkill(const LOT lot) {
	auto* table = CDClientManager::GetTable<CDObjectSkillsTable>();

	const auto results = table->Query([=](const CDObjectSkills& entry) {
		return entry.objectTemplate == static_cast<unsigned int>(lot);
		});

	for (const auto& result : results) {
		if (result.castOnType == 0) {
			return result.skillID;
		}
	}

	return 0;
}

std::vector<uint32_t> InventoryComponent::FindBuffs(Item* item, bool castOnEquip) const {
	std::vector<uint32_t> buffs;
	if (item == nullptr) return buffs;
	auto* table = CDClientManager::GetTable<CDObjectSkillsTable>();
	auto* behaviors = CDClientManager::GetTable<CDSkillBehaviorTable>();

	const auto results = table->Query([=](const CDObjectSkills& entry) {
		return entry.objectTemplate == static_cast<unsigned int>(item->GetLot());
		});

	auto* missions = static_cast<MissionComponent*>(m_Parent->GetComponent(eReplicaComponentType::MISSION));

	for (const auto& result : results) {
		if (result.castOnType == 1) {
			const auto entry = behaviors->GetSkillByID(result.skillID);

			if (entry.skillID == 0) {
				LOG("Failed to find buff behavior for skill (%i)!", result.skillID);

				continue;
			}

			if (missions != nullptr && castOnEquip) {
				missions->Progress(eMissionTaskType::USE_SKILL, result.skillID);
			}

			// If item is not a proxy, add its buff to the added buffs.
			if (item->GetParent() == LWOOBJID_EMPTY) buffs.push_back(static_cast<uint32_t>(entry.behaviorID));
		}
	}

	return buffs;
}

std::vector<uint32_t> InventoryComponent::FindEquippedJetPacks() const {
	std::vector<uint32_t> jetPacks;
	for (const auto& equipped : m_Equipped | std::views::values) {
		for (const auto behaviorID : FindBuffs(FindItemById(equipped.id), false)) {
			if (Behavior::GetBehaviorTemplate(behaviorID) == BehaviorTemplate::JETPACK) jetPacks.push_back(behaviorID);
		}
	}
	return jetPacks;
}

void InventoryComponent::RemoveGMItemsUnlessGM() {
	const auto* const character = m_Parent->GetCharacter();
	const auto* const user = character ? character->GetParentUser() : nullptr;
	if (!user || user->GetMaxGMLevel() > eGameMasterLevel::CIVILIAN) return;

	for (const auto lot : Inventory::GetAllGMItems()) {
		RemoveItem(lot, GetLotCount(lot), eInventoryType::ALL);
	}
}

void InventoryComponent::RecastEquippedJetPacks() const {
	for (const auto behaviorID : FindEquippedJetPacks()) SkillComponent::HandleUnmanaged(behaviorID, m_Parent->GetObjectID());
}

void InventoryComponent::SetNPCItems(const std::vector<LOT>& items) {
	m_Equipped.clear();

	NpcEquipSlots slots;

	for (const auto& item : items) {
		const auto& info = Inventory::FindItemComponent(item);

		UpdateSlot(info.equipLocation, slots.Make(static_cast<LOT>(item), 1, false), true);
	}

	Game::entityManager->SerializeEntity(m_Parent);
}

InventoryComponent::~InventoryComponent() {
	// The item objects go with their owner
	const auto itemObjects = m_ItemObjects;
	for (const auto& itemID : itemObjects | std::views::keys) DestroyItemObject(itemID);

	for (const auto& inventory : m_Inventories) {
		delete inventory.second;
	}

	m_Inventories.clear();

	for (auto* set : m_Itemsets) {
		delete set;
	}

	m_Itemsets.clear();
}

std::vector<Item*> InventoryComponent::GenerateProxies(Item* parent) {
	std::vector<Item*> proxies;

	auto subItems = parent->GetInfo().subItems;

	if (subItems.empty()) {
		return proxies;
	}

	subItems.erase(std::remove_if(subItems.begin(), subItems.end(), ::isspace), subItems.end());

	std::stringstream stream(subItems);
	std::string segment;
	std::vector<uint32_t> lots;

	while (std::getline(stream, segment, ',')) {
		try {
			lots.push_back(std::stoi(segment));
		} catch (std::invalid_argument& exception) {
			LOG("Failed to parse proxy (%s): (%s)!", segment.c_str(), exception.what());
		}
	}

	for (const auto lot : lots) {
		if (!Inventory::IsValidItem(lot)) {
			continue;
		}

		auto* inventory = GetInventory(ITEM_SETS);

		auto* proxy = new Item(lot, inventory, inventory->FindEmptySlot(), 1, {}, parent->GetId(), false);

		EquipItem(proxy);

		proxies.push_back(proxy);
	}

	return proxies;
}

std::vector<Item*> InventoryComponent::FindProxies(const LWOOBJID parent) {
	auto* inventory = GetInventory(ITEM_SETS);

	std::vector<Item*> proxies;

	for (const auto& pair : inventory->GetItems()) {
		auto* item = pair.second;

		if (item->GetParent() == parent) {
			proxies.push_back(item);
		}
	}

	return proxies;
}

bool InventoryComponent::IsValidProxy(const LWOOBJID parent) {
	for (const auto& pair : m_Inventories) {
		const auto items = pair.second->GetItems();

		for (const auto& candidate : items) {
			auto* item = candidate.second;

			if (item->GetId() == parent) {
				return true;
			}
		}
	}

	return false;
}

bool InventoryComponent::IsParentValid(Item* root) {
	if (root->GetInfo().subItems.empty()) {
		return true;
	}

	const auto id = root->GetId();

	for (const auto& pair : m_Inventories) {
		const auto items = pair.second->GetItems();

		for (const auto& candidate : items) {
			auto* item = candidate.second;

			if (item->GetParent() == id) {
				return true;
			}
		}
	}

	return false;
}

void InventoryComponent::CheckProxyIntegrity() {
	std::vector<Item*> dead;

	for (const auto& pair : m_Inventories) {
		const auto& items = pair.second->GetItems();

		for (const auto& candidate : items) {
			auto* item = candidate.second;

			const auto parent = item->GetParent();

			if (parent == LWOOBJID_EMPTY) {
				continue;
			}

			if (IsValidProxy(parent)) {
				continue;
			}

			dead.push_back(item);
		}
	}

	for (auto* item : dead) {
		item->RemoveFromInventory();
	}

	dead.clear();

	/*
	for (const auto& pair : inventories)
	{
		const auto& items = pair.second->GetItems();

		for (const auto& candidate : items)
		{
			auto* item = candidate.second;

			const auto parent = item->GetParent();

			if (parent != LWOOBJID_EMPTY)
			{
				continue;
			}

			if (!item->IsEquipped())
			{
				continue;
			}

			if (IsParentValid(item))
			{
				continue;
			}

			dead.push_back(item);
		}
	}

	for (auto* item : dead)
	{
		item->RemoveFromInventory();
	}
	*/
}

void InventoryComponent::PurgeProxies(Item* item) {
	const auto root = item->GetParent();

	if (root != LWOOBJID_EMPTY) {
		Item* itemRoot = FindItemById(root);

		if (itemRoot != nullptr) {
			UnEquipItem(itemRoot);
		}

		return;
	}

	auto proxies = FindProxies(item->GetId());

	for (auto* proxy : proxies) {
		// Live told the client each proxy left the inventory (then UnEquipInventory and ChangeObjectWorldState,
		// from RemoveFromInventory)
		GameMessages::RemoveItemFromInventory removeItem;
		removeItem.target = m_Parent->GetObjectID();
		removeItem.eInvType = proxy->GetInventory()->GetType();
		removeItem.eLootTypeSource = static_cast<int32_t>(eLootSourceType::INVENTORY);
		removeItem.iObjID = proxy->GetId();
		removeItem.iObjTemplate = proxy->GetLot();
		removeItem.iRequestingObjID = item->GetId();
		removeItem.iStackCount = proxy->GetCount();
		removeItem.iStackRemaining = 0;
		if (m_Parent->IsPlayer()) removeItem.SendToClient(m_Parent->GetSystemAddress());

		proxy->RemoveFromInventory();
	}
}

namespace {
	// The effect an item plays on its wearer when it is equipped or unequipped, as LWOItemComponent::SendMessage
	// picks it from the equip location; none for the other locations
	std::u16string EquipEffectType(const std::string& equipLocation, const bool equip) {
		static const std::array<std::pair<std::string_view, std::u16string_view>, 6> SLOTS = { {
			{ "special_l", u"left" }, { "special_r", u"right" }, { "hair", u"head" },
			{ "clavicle", u"clavicle" }, { "chest", u"chest" }, { "legs", u"legs" },
		} };
		for (const auto& [location, slot] : SLOTS) {
			if (equipLocation == location) return std::u16string(equip ? u"equip-" : u"unequip-") + std::u16string(slot);
		}
		return u"";
	}
}

void InventoryComponent::SendEquipState(const Item& item, const bool equipped) const {
	// Live sent every equip and unequip to everyone, proxies included
	GameMessages::ChangeObjectWorldState worldState;
	worldState.target = item.GetId();
	worldState.newState = equipped ? eObjectWorldState::ATTACHED : eObjectWorldState::INVENTORY;
	worldState.Send(UNASSIGNED_SYSTEM_ADDRESS);

	// The client plays no equip effect for noEquipAnimation items; live played no unequip effect for proxies (they
	// go with their item)
	const auto& info = item.GetInfo();
	if (equipped ? info.noEquipAnimation : item.GetParent() != LWOOBJID_EMPTY) return;

	GameMessages::PlayFXEffect effect;
	effect.target = m_Parent->GetObjectID();
	if (info.equipEffects != 0) {
		effect.effectID = static_cast<int32_t>(info.equipEffects);
		effect.effectType = equipped ? u"equip" : u"unequip";
	} else {
		effect.effectType = EquipEffectType(info.equipLocation, equipped);
	}
	if (effect.effectType.empty()) return;
	effect.priority = 1.07f;
	effect.Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void InventoryComponent::SendUncastEquipSkills(const Item& item) const {
	// Proxies' equip skills aren't cast (FindBuffs), so there is nothing to uncast
	if (item.GetParent() != LWOOBJID_EMPTY || !m_Parent->IsPlayer()) return;
	for (const auto& skill : CDClientManager::GetTable<CDObjectSkillsTable>()->Get(item.GetLot())) {
		if (skill.castOnType != 1) continue;
		GameMessages::UncastSkill uncast;
		uncast.target = m_Parent->GetObjectID();
		uncast.skillID = static_cast<int32_t>(skill.skillID);
		uncast.SendToClient(m_Parent->GetSystemAddress());
	}
}

bool InventoryComponent::SetSkill(int32_t slot, uint32_t skillId) {
	BehaviorSlot behaviorSlot = BehaviorSlot::Invalid;
	if (slot == 1) behaviorSlot = BehaviorSlot::Primary;
	else if (slot == 2) behaviorSlot = BehaviorSlot::Offhand;
	else if (slot == 3) behaviorSlot = BehaviorSlot::Neck;
	else if (slot == 4) behaviorSlot = BehaviorSlot::Head;
	else if (slot == 5) behaviorSlot = BehaviorSlot::Consumable;
	else return false;
	return SetSkill(behaviorSlot, skillId);
}

bool InventoryComponent::SetSkill(BehaviorSlot slot, uint32_t skillId) {
	if (skillId == 0) return false;
	const auto index = m_Skills.find(slot);
	if (index != m_Skills.end()) {
		const auto old = index->second;
		// Only remove the old skill from the client if no other slot still holds it.
		// The client's acquiredSkillsInfo is keyed by skillID (one entry per skill),
		// so RemoveSkill clears it globally — sending it while another slot still uses
		// the same skillID would break that slot on the client.
		const auto usedElsewhere = std::ranges::any_of(m_Skills, [&](const auto& pair) {
			return pair.first != slot && pair.second == old;
		});
		if (!usedElsewhere) {
			GameMessages::RemoveSkill removeSkill;
			removeSkill.target = m_Parent->GetObjectID();
			removeSkill.skillID = old;
			removeSkill.SendToClient(m_Parent->GetSystemAddress());
		}
	}

	// Only send AddSkill if the client doesn't already know about this skillID.
	// The client early-exits on duplicate AddSkill (same skillID already in
	// acquiredSkillsInfo) without updating the slot — so only send when it's new.
	const auto alreadyKnown = std::ranges::any_of(m_Skills, [&](const auto& pair) {
		return pair.first != slot && pair.second == skillId;
	});
	if (!alreadyKnown) {
		GameMessages::AddSkill addSkill;
		addSkill.target = m_Parent->GetObjectID();
		addSkill.skillID = skillId;
		addSkill.slotID = slot;
		addSkill.SendToClient(m_Parent->GetSystemAddress());
	}

	m_Skills.insert_or_assign(slot, skillId);
	return true;
}

void InventoryComponent::UpdateGroup(const GroupUpdate& groupUpdate) {
	if (groupUpdate.groupId.empty()) return;

	// The model vault shares the models' groups (the client's m_VaultToPlayerInventory: VAULT_MODELS -> MODELS)
	const auto inventory = groupUpdate.inventory == eInventoryType::VAULT_MODELS ? eInventoryType::MODELS : groupUpdate.inventory;
	if (inventory != eInventoryType::BRICKS && inventory != eInventoryType::MODELS) {
		LOG("Invalid inventory type for grouping %s", StringifiedEnum::ToString(groupUpdate.inventory).data());
		return;
	}

	auto& groups = m_Groups[inventory];
	auto groupItr = std::ranges::find_if(groups, [&groupUpdate](const Group& group) {
		return group.groupId == groupUpdate.groupId;
		});

	// As LWOInventoryComponent_Common::msgUpdateInventoryGroup: adding a group that exists does nothing
	if (groupUpdate.command == GroupUpdateCommand::ADD && groupItr != groups.end()) return;

	if (groupUpdate.command != GroupUpdateCommand::ADD && groupItr == groups.end()) {
		LOG("Group %s not found in inventory %s. Cannot process command.", groupUpdate.groupId.c_str(), StringifiedEnum::ToString(groupUpdate.inventory).data());
		return;
	}

	const auto unlockedGroups = std::ranges::count_if(groups, [](const Group& group) { return !group.locked; });
	if (groupUpdate.command == GroupUpdateCommand::ADD && !groupUpdate.locked && unlockedGroups >= MaximumGroupCount) {
		LOG("Cannot add group to inventory %s. Maximum group count reached.", StringifiedEnum::ToString(groupUpdate.inventory).data());
		return;
	}

	switch (groupUpdate.command) {
	case GroupUpdateCommand::ADD: {
		auto& group = groups.emplace_back();
		group.groupId = groupUpdate.groupId;
		group.groupName = groupUpdate.groupName;
		group.locked = groupUpdate.locked;
		break;
	}
	case GroupUpdateCommand::ADD_LOT: {
		// msgUpdateInventoryGroupContents: an unlocked group holds at most 1000 LOTs
		if (!groupItr->locked && groupItr->lots.size() >= MaximumGroupLotCount) break;
		groupItr->lots.insert(groupUpdate.lot);
		break;
	}
	case GroupUpdateCommand::REMOVE: {
		groups.erase(groupItr);
		break;
	}
	case GroupUpdateCommand::REMOVE_LOT: {
		groupItr->lots.erase(groupUpdate.lot);
		break;
	}
	case GroupUpdateCommand::CLEAR_LOTS: {
		groupItr->lots.clear();
		break;
	}
	case GroupUpdateCommand::MODIFY: {
		groupItr->groupName = groupUpdate.groupName;
		break;
	}
	default: {
		LOG("Invalid group update command %i", groupUpdate.command);
		break;
	}
	}
}

void InventoryComponent::UpdateGroupXml(tinyxml2::XMLElement& groups) const {
	for (const auto& [inventory, groupsData] : m_Groups) {
		for (const auto& group : groupsData) {
			auto* const groupElement = groups.InsertNewChildElement("grp");

			groupElement->SetAttribute("id", group.groupId.c_str());
			groupElement->SetAttribute("n", group.groupName.c_str());
			groupElement->SetAttribute("t", static_cast<uint32_t>(inventory));
			groupElement->SetAttribute("u", group.locked ? 1 : 0);
			std::ostringstream lots;
			bool first = true;
			for (const auto lot : group.lots) {
				if (!first) lots << ' ';
				first = false;

				lots << lot;
			}
			groupElement->SetAttribute("l", lots.str().c_str());
		}
	}
}

void InventoryComponent::LoadGroupXml(const tinyxml2::XMLElement& groups) {
	auto* groupElement = groups.FirstChildElement("grp");

	while (groupElement) {
		const char* groupId = nullptr;
		const char* groupName = nullptr;
		const char* lots = nullptr;
		uint32_t inventory = eInventoryType::INVALID;

		groupElement->QueryStringAttribute("id", &groupId);
		groupElement->QueryStringAttribute("n", &groupName);
		groupElement->QueryStringAttribute("l", &lots);
		groupElement->QueryAttribute("t", &inventory);
		bool locked = false;
		groupElement->QueryBoolAttribute("u", &locked);

		if (!groupId || !groupName || !lots) {
			LOG("Failed to load group from xml id %i name %i lots %i",
				groupId == nullptr, groupName == nullptr, lots == nullptr);
		} else {
			auto& group = m_Groups[static_cast<eInventoryType>(inventory)].emplace_back();
			group.groupId = groupId;
			group.groupName = groupName;
			group.locked = locked;

			for (const auto& lotStr : GeneralUtils::SplitString(lots, ' ')) {
				auto lot = GeneralUtils::TryParse<LOT>(lotStr);
				if (lot) group.lots.insert(*lot);
			}
		}

		groupElement = groupElement->NextSiblingElement("grp");
	}
}

void InventoryComponent::RetroactiveVaultSize() {
	auto* const itemsVault = GetInventory(eInventoryType::VAULT_ITEMS);
	auto* const modelVault = GetInventory(eInventoryType::VAULT_MODELS);

	if (itemsVault->GetSize() == modelVault->GetSize()) return;

	modelVault->SetSize(itemsVault->GetSize());
}

void InventoryComponent::RegenerateItemIDs() {
	for (auto* const inventory : m_Inventories | std::views::values) {
		inventory->RegenerateItemIDs();
	}
}

std::string DebugInvToString(const eInventoryType inv, bool verbose) {
	switch (inv) {
	case ITEMS:
		return "Backpack";
	case VAULT_ITEMS:
		return "Bank";
	case BRICKS:
		return verbose ? "Bricks" : "Bricks (contents only shown in high-detail report)";
	case MODELS_IN_BBB:
		return "Models in BBB";
	case TEMP_ITEMS:
		return "Temp Equip";
	case MODELS:
		return verbose ? "Model" : "Model (contents only shown in high-detail report)";
	case TEMP_MODELS:
		return "Module";
	case BEHAVIORS:
		return "B3 Behavior";
	case PROPERTY_DEEDS:
		return "Property";
	case BRICKS_IN_BBB:
		return "Brick In BBB";
	case VENDOR:
		return "Vendor";
	case VENDOR_BUYBACK:
		return "BuyBack";
	case QUEST:
		return "Quest";
	case DONATION:
		return "Donation";
	case VAULT_MODELS:
		return "Bank Model";
	case ITEM_SETS:
		return "Bank Behavior";
	case INVALID:
		return "Invalid";
	case ALL:
		return "All";
	}

	return "";
}

bool InventoryComponent::OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	auto& cmpt = reportInfo.info->PushDebug("Inventory");
	cmpt.PushDebug<AMFIntValue>("Component ID") = GetComponentID();
	uint32_t numItems = 0;
	for (auto* inventory : m_Inventories | std::views::values) numItems += inventory->GetItems().size();
	cmpt.PushDebug<AMFIntValue>("Inventory Item Count") = numItems;

	auto& itemsInBags = cmpt.PushDebug("Items in bags");
	for (const auto& [id, inventoryMut] : m_Inventories) {
		if (!inventoryMut) continue;
		const auto* const inventory = inventoryMut;
		auto& curInv = itemsInBags.PushDebug(DebugInvToString(id, reportInfo.bVerbose) + " - " + std::to_string(id));
		for (uint32_t i = 0; i < inventory->GetSize(); i++) {
			const auto* const item = inventory->FindItemBySlot(i);
			if (!item) continue;

			std::stringstream ss;
			ss << "%[Objects_" << item->GetLot() << "_name] Slot " << item->GetSlot();
			auto& slot = curInv.PushDebug(ss.str());
			slot.PushDebug<AMFStringValue>("Object ID", "LWOOBJID") = std::to_string(item->GetId());
			slot.PushDebug<AMFIntValue>("LOT", "LOT") = item->GetLot();
			if (item->GetSubKey() != LWOOBJID_EMPTY) slot.PushDebug<AMFStringValue>("Subkey", "LWOOBJID") = std::to_string(item->GetSubKey());
			slot.PushDebug<AMFIntValue>("Count") = item->GetCount();
			slot.PushDebug<AMFIntValue>("Slot") = item->GetSlot();
			slot.PushDebug<AMFBoolValue>("Bind on pickup") = item->GetInfo().isBOP;
			slot.PushDebug<AMFBoolValue>("Bind on equip") = item->GetInfo().isBOE;
			slot.PushDebug<AMFBoolValue>("Is currently bound") = item->GetBound();
			auto& extra = slot.PushDebug("Extra Info");
			for (const auto& setting : item->GetConfig().values | std::views::values) {
				if (setting) extra.PushDebug<AMFStringValue>(GeneralUtils::UTF16ToWTF8(setting->GetKey())) = setting->GetValueAsString();
			}
		}
	}

	auto& equipped = cmpt.PushDebug("Equipped Items");
	for (const auto& [location, info] : GetEquippedItems()) {
		std::stringstream ss;
		ss << "%[Objects_" << info.lot << "_name]";
		auto& equipSlot = equipped.PushDebug(ss.str());
		equipSlot.PushDebug<AMFStringValue>("Location") = location;
		equipSlot.PushDebug<AMFStringValue>("Object ID", "LWOOBJID") = std::to_string(info.id);
		equipSlot.PushDebug<AMFIntValue>("LOT", "LOT") = info.lot;
		equipSlot.PushDebug<AMFIntValue>("Slot") = info.slot;
		equipSlot.PushDebug<AMFIntValue>("Count") = info.count;
		auto& extra = equipSlot.PushDebug("Extra Info");
		for (const auto& setting : info.config.values | std::views::values) {
			if (setting) extra.PushDebug<AMFStringValue>(GeneralUtils::UTF16ToWTF8(setting->GetKey())) = setting->GetValueAsString();
		}
	}

	return true;
}

void InventoryComponent::OnEquipInventory(const GameMessages::EquipInventory& msg) {
	Item* item = FindItemById(msg.itemToEquip);
	if (!item) return;

	item->Equip();

	Game::entityManager->SerializeEntity(m_Parent);
}

void InventoryComponent::OnUnEquipInventory(const GameMessages::UnEquipInventory& msg) {
	auto* item = FindItemById(msg.itemToUnequip);

	if (!item) return;

	item->UnEquip();

	Game::entityManager->SerializeEntity(m_Parent);
}

void InventoryComponent::OnRemoveItemFromInventory(const GameMessages::RemoveItemFromInventory& msg) {
	// this is used for a lot more than just inventory trashing (trades, vendors, etc.) but for now since it's just used for that, that's all im going to implement
	auto* item = FindItemById(msg.iObjID);

	if (item == nullptr) {
		return;
	}

	// As LWOInventoryComponent_Common::msgRemoveItemFromInventory: no count means the whole stack, and a
	// stack holding fewer than asked is left alone
	const auto iStackCount = msg.iStackCount == 0 ? item->GetCount() : msg.iStackCount;
	if (item->GetCount() < iStackCount) return;

	// DoRemoveItemFromInventory skips equipped items when deleting
	if (msg.eLootTypeSource == GeneralUtils::ToUnderlying(eLootSourceType::DELETION) && item->IsEquipped()) return;

	if (msg.bConfirmed && !CanDelete(*item)) {
		LOG("%llu tried to delete %llu (LOT %i), which its deletion restriction does not allow", m_Parent->GetObjectID(), item->GetId(), item->GetLot());
		return;
	}

	if (msg.bConfirmed) {
		const auto itemType = static_cast<eItemType>(item->GetInfo().itemType);
		if (itemType == eItemType::MODEL || itemType == eItemType::LOOT_MODEL) {
			item->DisassembleModel(iStackCount);
		} else if (itemType == eItemType::VEHICLE) {
			Database::Get()->DeleteUgcBuild(item->GetSubKey());
		}
		auto lot = item->GetLot();
		item->SetCount(item->GetCount() - iStackCount, true);
		Game::entityManager->SerializeEntity(m_Parent);

		auto* missionComponent = m_Parent->GetComponent<MissionComponent>();

		if (missionComponent != nullptr) {
			missionComponent->Progress(eMissionTaskType::GATHER, lot, LWOOBJID_EMPTY, "", -iStackCount);
		}
	}
}

eInventoryType InventoryComponent::GetInventoryTypeForMove(const LOT lot, const eInventoryType inventory) {
	// LWOInventoryComponent_Common::GetInventoryTypeForLOT and, for the vaults (an unnamed client function: VAULT_ITEMS
	// and VAULT_MODELS), GetValueTypeForLOT: tables by item type; types out of range are ITEMS / VAULT_ITEMS
	const auto itemType = static_cast<eItemType>(Inventory::FindItemComponent(lot).itemType);
	const bool vault = inventory == VAULT_ITEMS || inventory == VAULT_MODELS;
	switch (itemType) {
	case eItemType::BRICK: return vault ? INVALID : BRICKS;
	case eItemType::BEHAVIOR: return vault ? INVALID : BEHAVIORS;
	case eItemType::PROPERTY: return vault ? INVALID : PROPERTY_DEEDS;
	case eItemType::QUEST_OBJECT: return vault ? INVALID : QUEST;
	case eItemType::MODEL:
	case eItemType::PET_INVENTORY_ITEM:
	case eItemType::LOOT_MODEL:
	case eItemType::VEHICLE:
	case eItemType::MOUNT:
		return vault ? VAULT_MODELS : MODELS;
	default: return vault ? VAULT_ITEMS : ITEMS;
	}
}

void InventoryComponent::OnMoveItemInInventory(const GameMessages::MoveItemInInventory& msg) {
	// As LWOInventoryComponent_Common::msgMoveItemInInventory: the item is looked up in its inventory, and
	// moves only to the inventory its LOT belongs in (or that inventory's vault)
	const auto sourceType = static_cast<eInventoryType>(msg.inventoryType);
	const auto source = m_Inventories.find(sourceType);
	if (source == m_Inventories.end()) return;

	auto* const item = source->second->FindItemById(msg.iObjID);
	if (!item) return;

	const auto destinationType = msg.destInvType != INVALID ? static_cast<eInventoryType>(msg.destInvType) : sourceType;
	if (GetInventoryTypeForMove(item->GetLot(), destinationType) != destinationType) return;
	const auto destination = m_Inventories.find(destinationType);
	if (destination == m_Inventories.end()) return;

	// The item in the slot moved to swaps places with it: back to the moved item's slot and inventory, so it must
	// belong there
	const auto slot = static_cast<uint32_t>(msg.slot);
	auto* const swapped = destination->second->FindItemBySlot(slot);
	if (swapped && swapped != item && GetInventoryTypeForMove(swapped->GetLot(), sourceType) != sourceType) return;

	if (destinationType != sourceType) {
		item->SetInventory(destination->second);
		item->SetSlot(slot); // the swapped item takes the moved item's old slot
		if (swapped && swapped != item) swapped->SetInventory(source->second);
	} else {
		item->SetSlot(slot);
	}

	Game::entityManager->SerializeEntity(m_Parent);
}

void InventoryComponent::OnMoveItemBetweenInventoryTypes(const GameMessages::MoveItemBetweenInventoryTypes& msg) {
	auto showFlyingLoot = msg.showFlyingLoot;
	auto* item = FindItemById(msg.objectID);

	if (!item) {
		// Attempt to find the item by lot in inventory A since A is the source inventory.
		item = FindItemByLot(msg.templateID, static_cast<eInventoryType>(msg.inventoryTypeA));
		if (!item) {
			// As a final resort, try to find the item in its default inventory based on type.
			item = FindItemByLot(msg.templateID);
			if (!item) {
				return;
			}
		}
	}

	if (m_Parent->GetCharacter() && PropertyEditorComponent::InBuildMode(m_Parent)) {
		showFlyingLoot = false;
	}

	MoveItemToInventory(item, msg.inventoryTypeB, msg.stackCount, showFlyingLoot);
	Game::entityManager->SerializeEntity(m_Parent);
}

void InventoryComponent::OnRequestMoveItemBetweenInventoryTypes(const GameMessages::RequestMoveItemBetweenInventoryTypes& msg, const SystemAddress& sysAddr) {
	GameMessages::ResponseMoveItemBetweenInventoryTypes response;
	response.target = m_Parent->GetObjectID();
	response.inventoryTypeDestination = msg.invTypeDst;
	response.inventoryTypeSource = msg.invTypeSrc;

	if (msg.itemID != LWOOBJID_EMPTY) {
		auto* item = FindItemById(msg.itemID);

		if (!item) {
			response.response = eReponseMoveItemBetweenInventoryTypeCode::FAIL_ITEM_NOT_FOUND;
			response.SendToClient(sysAddr);
			return;
		}

		if (item->GetLot() == 6086) { // Thinking hat
			response.response = eReponseMoveItemBetweenInventoryTypeCode::FAIL_CANT_MOVE_THINKING_HAT;
			response.SendToClient(sysAddr);
			return;
		}

		auto* destInv = GetInventory(msg.invTypeDst);
		if (destInv && destInv->GetEmptySlots() == 0) {
			response.response = eReponseMoveItemBetweenInventoryTypeCode::FAIL_INV_FULL;
			response.SendToClient(sysAddr);
			return;
		}

		// Despawn the pet if we are moving that pet to the vault.
		if (auto* const petControl = m_Parent->GetComponent<PetControlComponent>()) {
			auto* const petComponent = petControl->GetActivePet();
			if (petComponent && petComponent->GetDatabaseId() == item->GetSubKey()) petControl->DespawnPet();
		}

		MoveItemToInventory(item, msg.invTypeDst, msg.iStackCount, msg.showFlyingLoot, false, false, msg.destSlot);
		response.response = eReponseMoveItemBetweenInventoryTypeCode::SUCCESS;
		response.SendToClient(sysAddr);
	}
}

void InventoryComponent::OnClientItemConsumed(const GameMessages::ClientItemConsumed& msg) {
	auto* item = FindItemById(msg.item);
	if (item == nullptr) {
		return;
	}
	LOT itemLot = item->GetLot();

	m_RecentlyConsumed.emplace_back(msg.item, itemLot);
	if (m_RecentlyConsumed.size() > RECENTLY_CONSUMED_KEPT) m_RecentlyConsumed.pop_front();
	item->Consume();

	auto* missions = static_cast<MissionComponent*>(m_Parent->GetComponent(eReplicaComponentType::MISSION));
	if (missions != nullptr) {
		missions->Progress(eMissionTaskType::USE_ITEM, itemLot);
	}
}

LOT InventoryComponent::GetItemOrConsumedLot(const LWOOBJID id) const {
	if (const auto* const item = FindItemById(id)) return item->GetLot();
	for (const auto& [consumedID, lot] : m_RecentlyConsumed) {
		if (consumedID == id) return lot;
	}
	return LOT_NULL;
}

void InventoryComponent::OnUseNonEquipmentItem(const GameMessages::UseNonEquipmentItem& msg) {
	auto* item = FindItemById(msg.itemToUse);
	if (!item) return;

	// As LWOInventoryComponent_Common::msgUseNonEquipmentItem: nothing is used while GetStunned says
	// canUseItem is false (LWOControllablePhysComponent::msgGetStunned: stunned from using items, or dead)
	auto* const physics = m_Parent->GetComponent<ControllablePhysicsComponent>();
	GameMessages::IsDead isDead{};
	isDead.target = m_Parent->GetObjectID();
	const bool dead = m_Parent->HandleMsg(isDead) && isDead.bDead;
	if (physics && (physics->GetStunnedFromUsingItems() || dead)) return;

	item->UseNonEquip(item);
}

void InventoryComponent::OnUpdateInventoryGroup(const GameMessages::UpdateInventoryGroup& msg) {
	GroupUpdate groupUpdate;
	groupUpdate.groupId = msg.groupID;
	groupUpdate.inventory = msg.inventoryType;
	// msgUpdateInventoryGroup cuts names to 64 characters
	groupUpdate.groupName = GeneralUtils::UTF16ToWTF8(msg.groupName.substr(0, MaximumGroupNameLength));
	groupUpdate.locked = msg.locked;

	if (msg.action == "ADD") groupUpdate.command = GroupUpdateCommand::ADD;
	else if (msg.action == "MODIFY") groupUpdate.command = GroupUpdateCommand::MODIFY;
	else if (msg.action == "REMOVE") groupUpdate.command = GroupUpdateCommand::REMOVE;
	else {
		LOG("Invalid action %s", msg.action.c_str());
		return;
	}

	UpdateGroup(groupUpdate);
}

void InventoryComponent::OnUpdateInventoryGroupContents(const GameMessages::UpdateInventoryGroupContents& msg) {
	GroupUpdate groupUpdate;

	if (msg.action == "ADD") groupUpdate.command = GroupUpdateCommand::ADD_LOT;
	else if (msg.action == "REMOVE") groupUpdate.command = GroupUpdateCommand::REMOVE_LOT;
	else if (msg.action == "CLEAR") groupUpdate.command = GroupUpdateCommand::CLEAR_LOTS;
	else {
		LOG("Invalid action %s", msg.action.c_str());
		return;
	}

	groupUpdate.groupId = msg.groupID;
	groupUpdate.inventory = msg.inventoryType;
	groupUpdate.lot = msg.lot;

	UpdateGroup(groupUpdate);
}

bool InventoryComponent::MsgEquipInventory(GameMessages::EquipInventoryEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	OnEquipInventory(event.msg);
	return true;
}

bool InventoryComponent::MsgUnEquipInventory(GameMessages::UnEquipInventoryEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	OnUnEquipInventory(event.msg);
	return true;
}

bool InventoryComponent::MsgRemoveItemFromInventory(GameMessages::RemoveItemFromInventoryEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	OnRemoveItemFromInventory(event.msg);
	return true;
}

bool InventoryComponent::MsgMoveItemInInventory(GameMessages::MoveItemInInventoryEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	OnMoveItemInInventory(event.msg);
	return true;
}

bool InventoryComponent::MsgMoveItemBetweenInventoryTypes(GameMessages::MoveItemBetweenInventoryTypesEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	OnMoveItemBetweenInventoryTypes(event.msg);
	return true;
}

bool InventoryComponent::MsgRequestMoveItemBetweenInventoryTypes(GameMessages::RequestMoveItemBetweenInventoryTypesEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	const auto& request = event.msg;
	if (request.invTypeDst != request.invTypeSrc) {
		OnRequestMoveItemBetweenInventoryTypes(request, event.sysAddr);
		return true;
	}

	GameMessages::ResponseMoveItemBetweenInventoryTypes response;
	response.target = m_Parent->GetObjectID();
	response.inventoryTypeDestination = request.invTypeDst;
	response.inventoryTypeSource = request.invTypeSrc;
	response.response = eReponseMoveItemBetweenInventoryTypeCode::FAIL_GENERIC;
	response.SendToClient(event.sysAddr);
	return true;
}

bool InventoryComponent::MsgMoveInventoryBatch(GameMessages::MoveInventoryBatchEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	MoveBetweenBrickBags(event.msg);
	return true;
}

void InventoryComponent::MoveBetweenBrickBags(const GameMessages::MoveInventoryBatch& move) {
	const auto isBrickBag = [](const eInventoryType type) { return type == eInventoryType::BRICKS || type == eInventoryType::BRICKS_IN_BBB; };
	if (!isBrickBag(move.srcBag) || !isBrickBag(move.dstBag) || move.srcBag == move.dstBag || move.moveLOT == LOT_NULL || move.count == 0) {
		LOG_DEBUG("Ignoring MoveInventoryBatch from %i to %i of %i", move.srcBag, move.dstBag, move.moveLOT);
		return;
	}

	auto* source = GetInventory(move.srcBag);
	if (!source) return;

	const auto available = source->GetLotCount(move.moveLOT);
	const auto toMove = std::min(move.count, available);
	if (toMove == 0 || (!move.bAllowPartial && toMove < move.count)) {
		LOG("Player %llu moved %u of %i between brick inventories but has %u", m_Parent->GetObjectID(), move.count, move.moveLOT, available);
		return;
	}

	EconomyLedger::ScopedItemTransfer moving;
	// The client already took them out of the source bag, so that side is silent
	Item* item = move.startObjectID != LWOOBJID_EMPTY ? FindItemById(move.startObjectID) : nullptr;
	uint32_t left = toMove;
	while (left > 0) {
		if (!item || item->GetInventory() != source || item->GetLot() != move.moveLOT) item = source->FindItemByLot(move.moveLOT);
		if (!item) break;
		const auto delta = std::min(item->GetCount(), left);
		left -= delta;
		item->SetCount(item->GetCount() - delta, true, false);
		item = nullptr;
	}

	const auto moved = toMove - left;
	if (moved == 0) return;
	ReceiveItem(LWOOBJID_EMPTY, move.moveLOT, moved, eLootSourceType::RELOCATE, {}, LWOOBJID_EMPTY, false,
		{ .inventory = move.dstBag, .showFlyingLoot = move.showFlyingLoot, .sourceInventory = move.srcBag });
}

bool InventoryComponent::MsgPushEquippedItemsState(GameMessages::PushEquippedItemsStateEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	PushEquippedItems();
	return true;
}

bool InventoryComponent::MsgPopEquippedItemsState(GameMessages::PopEquippedItemsStateEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	PopEquippedItems();
	Game::entityManager->SerializeEntity(m_Parent); // so it updates on client side
	return true;
}

bool InventoryComponent::MsgResyncEquipment(GameMessages::ResyncEquipmentEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	ResyncEquipment();
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool InventoryComponent::MsgClientItemConsumed(GameMessages::ClientItemConsumedEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	OnClientItemConsumed(event.msg);
	return true;
}

bool InventoryComponent::MsgUseNonEquipmentItem(GameMessages::UseNonEquipmentItemEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	OnUseNonEquipmentItem(event.msg);
	return true;
}

bool InventoryComponent::MsgSetConsumableItem(GameMessages::SetConsumableItemEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	SetConsumable(event.msg.itemTemplateID);
	return true;
}

bool InventoryComponent::MsgUpdateInventoryGroup(GameMessages::UpdateInventoryGroupEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	OnUpdateInventoryGroup(event.msg);
	return true;
}

bool InventoryComponent::MsgUpdateInventoryGroupContents(GameMessages::UpdateInventoryGroupContentsEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	OnUpdateInventoryGroupContents(event.msg);
	return true;
}

bool InventoryComponent::MsgPickupItem(GameMessages::PickupItemEvent& event) {
	const auto& pickupItemMsg = event.msg;

	if (event.IsFromClient()) {
		if (!event.SenderIsTarget(m_Parent)) return false;

		const auto* const team = TeamsComponent::GetTeam(m_Parent);
		LOG("Has team %i picking up %llu:%llu", team != nullptr, pickupItemMsg.lootID, pickupItemMsg.lootOwnerID);
		if (team) {
			for (const auto memberId : team->GetMembers()) {
				GameMessages::PickupItemEvent memberEvent(pickupItemMsg);
				memberEvent.Send(memberId);
				GameMessages::TeamPickupItem teamPickupMsg{};
				teamPickupMsg.target = pickupItemMsg.lootID;
				teamPickupMsg.lootID = pickupItemMsg.lootID;
				teamPickupMsg.lootOwnerID = pickupItemMsg.lootOwnerID;
				const auto* const memberEntity = Game::entityManager->GetEntity(memberId);
				if (memberEntity) teamPickupMsg.Send(memberEntity->GetSystemAddress());
			}
		} else {
			PickupItem(pickupItemMsg.lootID);
		}
		return true;
	}

	// Sent by the server to a team member: the loot is theirs to pick up, or someone else's to forget
	if (m_Parent->GetObjectID() == pickupItemMsg.lootOwnerID) {
		PickupItem(pickupItemMsg.lootID);
		return true;
	}

	return ForgetDroppedLoot(pickupItemMsg.lootID);
}

bool InventoryComponent::MoveModularBuildToModels(const LOT templateID) {
	LOG("Build and move");

	auto* const item = FindItemByLot(templateID, TEMP_MODELS);
	if (!item) return false;

	MoveItemToInventory(item, eInventoryType::MODELS, 1, false, true);
	return true;
}

bool InventoryComponent::DisassembleModularBuild(const LWOOBJID modelID) {
	auto* const item = FindItemById(modelID);
	if (!item) return false;

	item->Disassemble(TEMP_MODELS);

	Database::Get()->DeleteUgcBuild(item->GetSubKey());

	item->SetCount(item->GetCount() - 1, false, false, true, eLootSourceType::QUICKBUILD);
	return true;
}

void InventoryComponent::AddDroppedLoot(const Loot::Info& info) {
	if (!m_Parent->IsPlayer()) return;

	LOG("Player %llu has been allowed to pickup %i with id %llu", m_Parent->GetObjectID(), info.lot, info.id);
	m_DroppedLoot[info.id] = info;
}

void InventoryComponent::PickupItem(const LWOOBJID& objectID) {
	if (!m_Parent->IsPlayer()) return;
	auto* const characterComponent = m_Parent->GetComponent<CharacterComponent>();
	if (!characterComponent) return;

	const auto itr = m_DroppedLoot.find(objectID);
	if (itr == m_DroppedLoot.end()) return;

	// A copy: the entry is erased below, and casting the powerup's skills must not see it change
	const auto info = itr->second;
	characterComponent->TrackLOTCollection(info.lot);

	CDObjectsTable* objectsTable = CDClientManager::GetTable<CDObjectsTable>();
	const CDObjects& object = objectsTable->GetByID(info.lot);
	if (object.id != 0 && object.type == "Powerup") {
		auto* const skillsTable = CDClientManager::GetTable<CDObjectSkillsTable>();
		const auto skills = skillsTable->Query([&info](CDObjectSkills entry) {return (entry.objectTemplate == info.lot); });
		for (const auto& skill : skills) {
			const auto [skillComponent, missionComponent] = m_Parent->GetComponentsMut<SkillComponent, MissionComponent>();
			if (skillComponent) skillComponent->CastSkill(skill.skillID, m_Parent->GetObjectID(), m_Parent->GetObjectID(), skill.castOnType);

			if (missionComponent != nullptr) {
				missionComponent->Progress(eMissionTaskType::POWERUP, skill.skillID);
			}
		}
		EconomyLedger::RecordMapEvent(IEconomyLedger::eMapEvent::POWERUP_PICKUPS, info.lot, m_Parent->GetPosition(), 1, m_Parent);
	} else {
		// Live told the client which object the item dropped from (all 2,344 live pickups of a dropped item)
		LootMetrics metrics{};
		if (info.sourceLot != 0) metrics.sourceLot = info.sourceLot;
		AddItem(info.lot, info.count, eLootSourceType::PICKUP, eInventoryType::INVALID, {}, LWOOBJID_EMPTY, true, false, LWOOBJID_EMPTY, eInventoryType::INVALID, 1, false, -1, metrics);
	}

	m_DroppedLoot.erase(objectID);
}

bool InventoryComponent::ForgetDroppedLoot(const LWOOBJID& objectID) {
	if (!m_Parent->IsPlayer()) return false;

	const auto it = m_DroppedLoot.find(objectID);
	if (it != m_DroppedLoot.end()) {
		CDObjectsTable* objectsTable = CDClientManager::GetTable<CDObjectsTable>();
		const CDObjects& object = objectsTable->GetByID(it->second.lot);
		if (object.id != 0 && object.type == "Powerup") {
			return false; // Let powerups be duplicated
		}
		m_DroppedLoot.erase(it);
	}

	return true;
}

namespace {
	// A comma separated list of numbers; anything that is not a number is skipped
	std::vector<int64_t> ParseDeletionRestrictionIds(const std::string& ids) {
		std::vector<int64_t> parsed;
		for (auto part : GeneralUtils::SplitString(ids, ',')) {
			const auto first = part.find_first_not_of(" \t\r\n");
			if (first == std::string::npos) continue;
			part = part.substr(first, part.find_last_not_of(" \t\r\n") - first + 1);
			const auto value = GeneralUtils::TryParse<int64_t>(part);
			if (value) parsed.push_back(*value);
		}
		return parsed;
	}
}

bool InventoryComponent::CanDelete(const Item& item) const {
	// The object being ridden and the mount item are never deleted, not even by operators
	const auto* const possessor = m_Parent->GetComponent<PossessorComponent>();
	if (possessor && possessor->GetPossessable() == item.GetId()) return false;
	const auto* const mountControl = m_Parent->GetComponent<MountControlComponent>();
	if (mountControl && mountControl->GetMountInventoryID() == item.GetId()) return false;

	if (m_Parent->GetGMLevel() == eGameMasterLevel::OPERATOR) return true;

	const auto row = static_cast<int32_t>(item.GetInfo().delResIndex);
	if (row < 0) return true;

	std::set<int32_t> visited;
	return CheckDeletionRestriction(item.GetId(), row, visited);
}

bool InventoryComponent::CheckDeletionRestriction(const LWOOBJID itemId, const int32_t row, std::set<int32_t>& visited) const {
	// Rows that are missing, not restricted, of an unknown type or without IDs don't restrict anything
	const auto* const restriction = CDClientManager::GetTable<CDDeletionRestrictionsTable>()->Get(row);
	if (!restriction || !restriction->restricted) return true;

	const auto checkType = static_cast<eDeletionRestrictionCheckType>(restriction->checkType);
	if (checkType == eDeletionRestrictionCheckType::ALWAYS_RESTRICTED) return false;
	if (restriction->checkType < 0 || restriction->checkType > GeneralUtils::ToUnderlying(eDeletionRestrictionCheckType::ALWAYS_RESTRICTED)) return true;

	const auto ids = ParseDeletionRestrictionIds(restriction->ids);
	if (ids.empty()) return true;

	switch (checkType) {
	case eDeletionRestrictionCheckType::ANY_RESTRICTION:
	case eDeletionRestrictionCheckType::ALL_RESTRICTIONS: {
		if (!visited.insert(row).second) return true;
		const bool any = checkType == eDeletionRestrictionCheckType::ANY_RESTRICTION;
		bool result = !any;
		for (const auto id : ids) {
			const bool allowed = CheckDeletionRestriction(itemId, static_cast<int32_t>(id), visited);
			result = any ? (result || allowed) : (result && allowed);
		}
		visited.erase(row);
		return result;
	}
	case eDeletionRestrictionCheckType::ZONE: {
		const auto mapId = Game::zoneManager->GetZoneID().GetMapID();
		return std::ranges::find(ids, static_cast<int64_t>(mapId)) != ids.end();
	}
	case eDeletionRestrictionCheckType::LOTS_INCLUDED:
	case eDeletionRestrictionCheckType::LOTS_EXCLUDED: {
		// The other items the player has, in any inventory, not counting the one being deleted
		std::set<int64_t> missing(ids.begin(), ids.end());
		for (const auto& [type, inventory] : m_Inventories) {
			for (const auto& [id, other] : inventory->GetItems()) {
				if (id == itemId || !missing.contains(other->GetLot())) continue;
				if (checkType == eDeletionRestrictionCheckType::LOTS_INCLUDED) return true;
				missing.erase(other->GetLot());
				if (missing.empty()) return true;
			}
		}
		return false;
	}
	default:
		return true;
	}
}

void InventoryComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	const auto inventoryID = state.GetComponentID(eReplicaComponentType::INVENTORY);
	if (inventoryID > 0 || entity.GetCharacter()) {
		entity.AddComponent<InventoryComponent>(inventoryID);
	}
}

bool InventoryComponent::MsgGetInventoryItemInSlot(GameMessages::GetInventoryItemInSlot& msg) {
	if (msg.slot < 0) return true;
	const auto* const inventory = GetInventory(static_cast<eInventoryType>(msg.inventoryType));
	const auto* const item = inventory ? inventory->FindItemBySlot(static_cast<uint32_t>(msg.slot)) : nullptr;
	if (item) msg.itemID = item->GetId();
	return true;
}

bool InventoryComponent::MsgGetInvItemCount(GameMessages::GetInvItemCount& msg) {
	msg.itemCount = msg.iObjTemplate == LOT_NULL ? 0 : GetLotCount(msg.iObjTemplate);
	return true;
}

bool InventoryComponent::MsgAddItemToInventory(GameMessages::AddItemToInventory& msg) {
	if (msg.iObjTemplate == LOT_NULL || msg.iObjTemplate == 0 || msg.itemCount <= 0) return true;
	const auto before = GetLotCount(msg.iObjTemplate);
	// What doesn't fit: 0 mails it, 2 drops nothing (AddItem's sourceType)
	const int32_t overflow = msg.bMailItemsIfInvFull ? 0 : 2;
	AddItem(msg.iObjTemplate, static_cast<uint32_t>(msg.itemCount), static_cast<eLootSourceType>(msg.eLootTypeSource),
		static_cast<eInventoryType>(msg.invType < 0 ? INVALID : msg.invType), {}, LWOOBJID_EMPTY, msg.showFlyingLoot, false,
		msg.iSubkey, INVALID, overflow, msg.bBound);
	const auto after = GetLotCount(msg.iObjTemplate);
	msg.wasAdded = after > before;
	msg.itemsTotal = static_cast<int32_t>(after);
	const auto* const item = FindItemByLot(msg.iObjTemplate);
	msg.newObjID = item ? item->GetId() : LWOOBJID_EMPTY;
	return true;
}

bool InventoryComponent::MsgGetInventorySize(GameMessages::GetInventorySize& msg) {
	// Asking doesn't make the inventory: one the object hasn't got yet has its default size
	const auto type = static_cast<eInventoryType>(msg.inventoryType);
	const auto it = m_Inventories.find(type);
	msg.size = it != m_Inventories.end() ? it->second->GetSize() : GetDefaultInventorySize(type);
	return true;
}

bool InventoryComponent::MsgGetEquippedItemInfo(GameMessages::GetEquippedItemInfo& msg) {
	const auto it = m_Equipped.find(msg.slot);
	if (it == m_Equipped.end()) return true;
	msg.lotID = it->second.lot;
	msg.objectID = it->second.id;
	return true;
}

bool InventoryComponent::MsgCheckPlayerAssemblyForUniqueModuleByLOT(GameMessages::CheckPlayerAssemblyForUniqueModuleByLOT& msg) {
	GameMessages::ModuleAssemblyDBDataToLua answer;
	answer.target = msg.callbackTarget;
	answer.playerID = msg.playerID;
	// The parts are read from the items here, so the data is always there
	answer.bDataReady = true;
	// The built model's subkey picks its assembly (the rocket just built); without one every rocket of the template
	// is looked at. A subkey that isn't a number matches nothing.
	const bool everyRocket = msg.i64modelSubkey.empty();
	const auto subKey = everyRocket ? std::optional<LWOOBJID>{} : GeneralUtils::TryParse<LWOOBJID>(GeneralUtils::UTF16ToWTF8(msg.i64modelSubkey));
	// The parts are "<type>:<LOT>" joined by '+'
	const auto partText = ":" + std::to_string(msg.iObjTemplate);
	for (auto* const inventory : m_Inventories | std::views::values) {
		for (const auto* const item : inventory->GetItems() | std::views::values) {
			if (item->GetLot() != msg.iAssemblyTemplate) continue;
			if (!everyRocket && (!subKey || item->GetSubKey() != *subKey)) continue;
			answer.bAssemblyFound = true;
			const auto parts = item->GetConfig().values.find(u"assemblyPartLOTs");
			if (parts == item->GetConfig().values.end() || !parts->second) continue;
			for (const auto& part : GeneralUtils::SplitString(parts->second->GetValueAsString(), '+')) {
				const auto colon = part.find(':');
				if (colon != std::string::npos && part.substr(colon) == partText) answer.bModuleFound = true;
			}
		}
	}
	if (auto* const callback = Game::entityManager->GetEntity(msg.callbackTarget)) callback->HandleMsg(answer);
	return true;
}

#pragma once

#ifndef INVENTORYCOMPONENT_H
#define INVENTORYCOMPONENT_H

#include <deque>
#include <map>
#include <set>
#include <stack>


#include "BehaviorSlot.h"
#include "tinyxml2.h"

#include "dCommonVars.h"
#include "EquippedItem.h"
#include "Inventory.h"
#include "LDFFormat.h"
#include "Component.h"
#include "ItemSetPassiveAbility.h"
#include "PossessorComponent.h"
#include "eInventoryType.h"
#include "eReplicaComponentType.h"
#include "eLootSourceType.h"
#include "Loot.h"
#include "LootMetrics.h"

struct ObjectLoadState;

class Entity;
class ItemSet;

typedef std::map<std::string, EquippedItem> EquipmentMap;

enum class eItemType : int32_t;

namespace GameMessages {
	struct GetInvItemCount;
	struct AddItemToInventory;
	struct GetInventorySize;
	struct GetEquippedItemInfo;
	struct GetInventoryItemInSlot;
	struct GetObjectReportInfo;
	struct EquipInventory;
	struct UnEquipInventory;
	struct RemoveItemFromInventory;
	struct MoveItemInInventory;
	struct MoveItemBetweenInventoryTypes;
	struct RequestMoveItemBetweenInventoryTypes;
	struct ClientItemConsumed;
	struct UseNonEquipmentItem;
	struct UpdateInventoryGroup;
	struct UpdateInventoryGroupContents;
	struct MoveInventoryBatch;
	struct PushEquippedItemsState;
	struct PopEquippedItemsState;
	struct ResyncEquipment;
	struct SetConsumableItem;
	struct PickupItem;
	struct CheckPlayerAssemblyForUniqueModuleByLOT;
}

/**
 * Handles the inventory of entity, including the items they possess and have equipped. An entity can have inventories
 * of different types, each type representing a different group of items, see `eInventoryType` for a list of
 * inventories.
 */
// Where and how ReceiveItem puts items; the defaults suit items arriving from someone else
struct ReceiveItemOptions {
	eInventoryType inventory = INVALID;        // INVALID: the item's usual inventory
	bool showFlyingLoot = true;
	bool equip = false;
	int32_t preferredSlot = -1;
	eInventoryType sourceInventory = INVALID;  // set when moving between the player's own inventories
	LootMetrics metrics{};                     // where the items came from, sent with them (e.g. the mail or trade ID)
};

// Which item or stack ReceiveItem put the items in
struct ReceivedItem {
	LWOOBJID id = LWOOBJID_EMPTY;  // LWOOBJID_EMPTY if nothing could be added
	bool merged = false;           // joined a stack that was already there (and has a history of its own)
};

class InventoryComponent final : public Component {
public:
	struct Group {
		// Generated ID for the group. The ID is sent by the client and has the format user_group + Math.random() * UINT_MAX.
		std::string groupId;
		// Custom name assigned by the user.
		std::string groupName;
		// All the lots the user has in the group.
		std::set<LOT> lots;
		// Locked groups don't count toward MaximumGroupCount and have no LOT cap (saved as u)
		bool locked = false;
	};

	enum class GroupUpdateCommand {
		ADD,
		ADD_LOT,
		MODIFY,
		REMOVE,
		REMOVE_LOT,
		CLEAR_LOTS,
	};

	// Based on the command, certain fields will be used or not used.
	// for example, ADD_LOT wont use groupName, MODIFY wont use lots, etc.
	struct GroupUpdate {
		std::string groupId;
		std::string groupName;
		LOT lot;
		eInventoryType inventory;
		GroupUpdateCommand command;
		bool locked = false;
	};

	static constexpr uint32_t MaximumGroupCount = 50;
	static constexpr size_t MaximumGroupNameLength = 64; // UTF-16 characters
	static constexpr size_t MaximumGroupLotCount = 1000;

	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::INVENTORY;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);
	InventoryComponent(Entity* parent, const int32_t componentID);

	void LoadDataFromTemplate() override;

	void Run(float deltaTime) override;
	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;
	void LoadXml(const tinyxml2::XMLDocument& document);
	void WriteSaveData(tinyxml2::XMLDocument& document) override;

	/**
	 * Returns an inventory of the specified type, if it exists
	 * @param type the inventory type to find an inventory for
	 * @return the inventory of the specified type
	 */
	Inventory* GetInventory(eInventoryType type);

	// The size an inventory starts with when the server makes it
	static uint32_t GetDefaultInventorySize(eInventoryType type);

	/**
	 * Returns all the inventories this entity has, indexed by type
	 * @return all the inventories this entity has, indexed by type
	 */
	const std::map<eInventoryType, Inventory*>& GetInventories() const;

	/**
	 * Returns the amount of items this entity possesses of a certain LOT
	 * @param lot the lot to search for
	 * @return the amount of items this entity possesses the specified LOT
	 */
	uint32_t GetLotCount(LOT lot) const;

	/**
	 * Returns the amount of items this entity possesses of a certain LOT, leaving out what it sold to a vendor and
	 * can still buy back: the count the client's precondition check asks for (GetInvItemCount with ignoreBuyBack)
	 * @param lot the lot to search for
	 * @return the amount of items of the LOT outside the vendor buy back inventory
	 */
	uint32_t GetLotCountWithoutBuyBack(LOT lot) const;

	/**
	 * Returns the amount of items this entity possesses of a LOT, given that they're not in a temporary inventory
	 * (vendor buyback, vault, etc).
	 * @param lot the lot to search for
	 * @return the amount of items this entity possesses of the specified lot
	 */
	uint32_t GetLotCountNonTransfer(LOT lot, bool includeVault = true) const;

	/**
	 * Returns the items that are currently equipped by this entity
	 * @return the items that are currently equipped by this entity
	 */
	const EquipmentMap& GetEquippedItems() const;

	/**
	 * Adds an item to the inventory of the entity
	 * @param lot the lot to add
	 * @param count the amount of items to add
	 * @param inventoryType the inventory to add the item to
	 * @param config optional config for this item, used for example for rockets
	 * @param parent optional parent of this item, used for proxy items
	 * @param showFlyingLoot show a client animation if the item is added
	 * @param isModMoveAndEquip equips the item
	 * @param subKey optional sub ID of a related object, used by pets
	 * @param inventorySourceType if the inventory was moved, the source inventory
	 * @param sourceType the source of the item, used to determine if the item is dropped or mailed if the inventory is full
	 * @param bound whether this item is bound
	 * @param preferredSlot the preferred slot to store this item
	 * @param lootSourceType The source of the loot.  Defaults to none.
	 * @param metrics where the items came from (source LOT, mission, activity...), sent with them and not kept
	 */
	void AddItem(
		LOT lot,
		uint32_t count,
		eLootSourceType lootSourceType = eLootSourceType::NONE,
		eInventoryType inventoryType = INVALID,
		const LwoNameValue& config = {},
		LWOOBJID parent = LWOOBJID_EMPTY,
		bool showFlyingLoot = true,
		bool isModMoveAndEquip = false,
		LWOOBJID subKey = LWOOBJID_EMPTY,
		eInventoryType inventorySourceType = INVALID,
		int32_t sourceType = 0,
		bool bound = false,
		int32_t preferredSlot = -1,
		const LootMetrics& metrics = {}
	);

	/**
	 * Receive items that already exist elsewhere (another player's inventory, the mail), keeping them traceable:
	 * - a unique item (does not stack, or carries config/subkey) keeps its object id
	 * - stackable items merge into this inventory's stack of the same LOT if there is one, taking that stack's id;
	 *   with nothing to merge into, a whole stack keeps its id and a partial one gets a new id
	 * @param id the items' current object id, or LWOOBJID_EMPTY for part of a stack
	 * @return the object id of the item or stack that received them, and whether that stack was already there
	 */
	ReceivedItem ReceiveItem(LWOOBJID id, LOT lot, uint32_t count, eLootSourceType lootSourceType, const LwoNameValue& config = {}, LWOOBJID subKey = LWOOBJID_EMPTY, bool bound = false, const ReceiveItemOptions& options = {});

	// Whether items of this LOT are one of a kind rather than stacking
	static bool IsUniqueLot(LOT lot);

	/**
	 * Removes a LOT from the inventory
	 * @param lot the lot to remove
	 * @param count the number of items to remove
	 * @param inventoryType optional inventory type to remove the item from
	 * @param ignoreBound ignores bound items
	 * @param silent silently remove the item
	 * @param removalSource what took the items, sent with the removal (e.g. a quickbuild taking its item cost)
	 */
	bool RemoveItem(LOT lot, uint32_t count, eInventoryType inventoryType = INVALID, bool ignoreBound = false, bool silent = false, const ItemRemovalSource& removalSource = {});

	/**
	 * Moves an existing item to an inventory of the entity
	 * @param item the item to add
	 * @param inventory the inventory to add the item to
	 * @param count the number of items to add
	 * @param showFlyingLot displays UI animation to the user
	 * @param isModMoveAndEquip equips the item
	 * @param ignoreEquipped does not stack on equipped items
	 * @param preferredSlot the preferred slot to store the item in
	 */
	// What the player built with (TEMP_MODELS) goes back to their models: their own items, nothing is made
	void MoveTempModelsToModels();

	void MoveItemToInventory(Item* item, eInventoryType inventory, uint32_t count, bool showFlyingLot = true, bool isModMoveAndEquip = false, bool ignoreEquipped = false, int32_t preferredSlot = -1);

	/**
	 * Returns an item in the inventory by object ID
	 * @param id the id of the item to find
	 * @return item in the inventory by object ID
	 */
	Item* FindItemById(LWOOBJID id) const;

	// The other hand's equip location for special_r / special_l, empty for any other location
	static std::string OtherHand(const std::string& location);

	/**
	 * The LOT of an item in this inventory, or of one of the last items consumed (the client may send
	 * ClientItemConsumed before the cast of the item's skill); LOT_NULL when neither
	 */
	LOT GetItemOrConsumedLot(LWOOBJID id) const;

	/**
	 * Returns an item in the inventory that matches the specified LOT
	 * @param lot the lot of the item to find
	 * @param inventoryType optional inventory to search in
	 * @param ignoreEquipped ignores items that are equipped
	 * @param ignoreBound ignores items that are bound
	 * @return item in the inventory that matches the specified LOT
	 */
	Item* FindItemByLot(LOT lot, eInventoryType inventoryType = INVALID, bool ignoreEquipped = false, bool ignoreBound = false);

	/**
	 * Finds an item in the inventory that has the specified subkey, useful for pets
	 * @param id the subkey to look for
	 * @param inventoryType optional inventory type to search in
	 * @return item in the inventory that has the specified subkey
	 */
	Item* FindItemBySubKey(LWOOBJID id, eInventoryType inventoryType = INVALID);

	/**
	 * Checks if the entity has enough space for a batch of loot
	 * @param loot a map of items to add and how many to add
	 * @return whether the entity has enough space for all the items
	 */
	bool HasSpaceForLoot(const Loot::Return& loot);

	/**
	 * Whether all of these items would fit, as the client works it out before turning in a mission
	 * (LWOInventoryComponent_Common::CheckCanAddItems): the items to turn in are taken out first, the bag
	 * sizes grow by sizeIncrease, a unique item fails while one is held outside the buyback, then each item tops up
	 * stacks of its LOT and takes free slots. Nothing changes.
	 * @param items LOTs and counts to add
	 * @param itemsToTurnIn LOTs and counts taken from any inventory first
	 * @param sizeIncrease extra slots per inventory
	 */
	bool CanAddItems(const std::vector<std::pair<LOT, uint32_t>>& items, const std::vector<std::pair<LOT, uint32_t>>& itemsToTurnIn,
		const std::map<eInventoryType, uint32_t>& sizeIncrease) const;

	/**
	 * Equips an item in the specified slot
	 * @param location the location to store the item (e.g. chest, left hand, etc.)
	 * @param item the item to place
	 * @param keepCurrent stores the item in an additional temp slot if there's already an item equipped
	 */
	void UpdateSlot(const std::string& location, const EquippedItem& item, bool keepCurrent = false);

	/**
	 * Removes a slot from the inventory
	 * @param location the slot to remove
	 */
	void RemoveSlot(const std::string& location);

	/**
	 * Equips the given item, guesses the slot to equip it in
	 * @param item the item to equip
	 * @param skipChecks skips checks for equipping cars and rockets (e.g. no special behavior follows)
	 */
	void EquipItem(Item* item, bool skipChecks = false);

	/**
	 * Unequips an item from the inventory
	 * @param item the item to unequip
	 */
	void UnEquipItem(Item* item);

	/**
	 * Unequips an Item from the inventory
	 * @param item the Item to unequip
	 * @return if we were successful
	 */
	void HandlePossession(Item* item);

	/**
	 * Adds a buff related to equipping a lot to the entity
	 * @param item the item to find buffs for
	 */
	void ApplyBuff(Item* item) const;

	/**
	 * Removes buffs related to equipping a lot from the entity
	 * @param item the item to find buffs for
	 */
	void RemoveBuff(Item* item) const;

	/**
	 * Saves the equipped items into a temp state
	 */
	void PushEquippedItems();

	/**
	 * Unequips all the temporary items and equips the previous item state
	 */
	void PopEquippedItems();

	/**
	 * Marks the equipped items to be sent again with the next serialization (ResyncEquipment)
	 */
	void ResyncEquipment() { m_Dirty = true; }

	/**
	 * Returns if the entity has an item equipped of the given lot
	 * @param lot to lot to search for
	 * @return if the entity has an item equipped of the given lot
	 */
	bool IsEquipped(LOT lot) const;

	/**
	 * Checks and ensures that we have loaded the item set that might be related to this item
	 * @param lot the lot to check the item set for
	 */
	void CheckItemSet(LOT lot);

	/**
	 * Sets the current consumable lot
	 * @param lot the lot to set as consumable
	 */
	void SetConsumable(LOT lot);

	/**
	 * Returns the current consumable lot
	 * @return the current consumable lot
	 */
	LOT GetConsumable() const;

	/**
	 * Finds all the buffs related to a lot
	 * @param item the item to get the buffs for
	 * @param castOnEquip if true, the skill missions for these buffs will be progressed
	 * @return the buffs related to the specified lot
	 */
	std::vector<uint32_t> FindBuffs(Item* item, bool castOnEquip) const;

	/**
	 * The jetpack behaviors among the equip skills of the equipped items
	 */
	std::vector<uint32_t> FindEquippedJetPacks() const;

	/**
	 * Puts a player that wears a jetpack back in jetpack mode after a world load: live sent SetJetPackMode again
	 * shortly after the player's own construction in the next world, as the equip skill sends it
	 */
	void RecastEquippedJetPacks() const;

	/**
	 * After a world load: a player whose account is no GM loses every GM-only item
	 */
	void RemoveGMItemsUnlessGM();

	/**
	 * One DeletionRestrictions row (CheckDeletionRestrictionIndex). visited stops rows that refer back to
	 * themselves; the client lets such rows through.
	 */
	bool CheckDeletionRestriction(LWOOBJID itemId, int32_t row, std::set<int32_t>& visited) const;

	/**
	 * Initializes the equipped items with a list of items
	 * @param items the items to equip
	 */
	void SetNPCItems(const std::vector<LOT>& items);

	/**
	 * Adds a skill related to a passed item to the currently equipped skills
	 * @param lot the lot to add a skill for
	 */
	void AddItemSkills(LOT lot);

	/**
	 * Removes the skills related to the passed LOT from the currently equipped skills
	 * @param lot the lot to remove
	 */
	void RemoveItemSkills(LOT lot);

	/**
	 * Triggers one of the passive abilities from the equipped item set
	 * @param trigger the trigger to fire
	 */
	void TriggerPassiveAbility(PassiveAbilityTrigger trigger, Entity* target = nullptr);

	/**
	 * Returns the behavior slot for the given equipLocation string.
	 * This is the authoritative mapping used for skill slot assignment.
	 */
	static BehaviorSlot FindBehaviorSlot(const std::string& equipLocation);

	/**
	 * Checks if the inventory type is a temp inventory
	 * @param type the inventory type to check
	 * @return if the inventory type is a temp inventory
	 */
	static bool IsTransferInventory(eInventoryType type, bool includeVault = true);

	/**
	 * Finds the skill related to the passed LOT from the ObjectSkills table
	 * @param lot the lot to find
	 * @return the skill related to the passed LOT
	 */
	static uint32_t FindSkill(LOT lot);

	/**
	 * Item objects: an inventory item's own game object (its LOT's components and script, object ID = the item's ID,
	 * owner = this player). Server only: never constructed to clients, which make their own.
	 * Made (or reused) on equip and unequip, for the equipped items when the player is added to the world, and on
	 * UseNonEquipmentItem. Only LOTs with something to run get one: a script, a faction trigger (72), a module
	 * assembly (61) or a property component (36).
	 */
	static bool NeedsItemObject(LOT lot);
	Entity* LoadItemObject(Item& item);
	Entity* GetItemObject(LWOOBJID itemID) const;

	// Unequipped: the object goes ITEM_OBJECT_DELETE_DELAY seconds later (module assembly and property LOTs keep it)
	static constexpr float ITEM_OBJECT_DELETE_DELAY = 1.0f;
	void QueueItemObjectDelete(LWOOBJID itemID);

	// The item left the inventory: its object goes now
	void DestroyItemObject(LWOOBJID itemID);

	// The player was added to the world: every equipped item's object hears EquippedItemStartup, then the inventory is
	// ready (stat triggers only fire after this)
	void StartEquippedItems();
	bool IsInventoryReady() const { return m_InventoryReady; }

	std::map<BehaviorSlot, uint32_t> GetSkills() { return m_Skills; };

	void ClearSkills() { m_Skills.clear(); };

	bool SetSkill(int slot, uint32_t skillId);
	bool SetSkill(BehaviorSlot slot, uint32_t skillId);

	void UpdateGroup(const GroupUpdate& groupUpdate);
	const std::map<eInventoryType, std::vector<Group>>& GetGroups() const { return m_Groups; }


	void FixInvisibleItems();

	// Used to migrate a character version, no need to call outside of that context
	void RegenerateItemIDs();

	// Retroactively corrects the model vault size due to incorrect initialization in a previous patch (character
	// version migration)
	void RetroactiveVaultSize();

	bool OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);

	// The equipped sets' stat triggers (the client's faction trigger components on the items), run by the object's
	// faction trigger component for each CheckTriggersAndFireIfNeeded: the low armor trigger fires on every check
	// while armor is below 1, the low imagination trigger on every check while imagination is below 1 (its cooldown
	// limits it). The sets' own conditions (stat, operator, value) decide.
	void TriggerSetStat(SetTriggerStat stat, int32_t value);

	// Game messages received from the client (see InventoryMessages.h).
	void OnEquipInventory(const GameMessages::EquipInventory& msg);
	void OnUnEquipInventory(const GameMessages::UnEquipInventory& msg);
	void OnRemoveItemFromInventory(const GameMessages::RemoveItemFromInventory& msg);

	/**
	 * Whether the player may delete this item: its ItemComponent's DeletionRestrictions row, as the client checks it
	 * (LWOInventoryComponent_Common::CanRemoveFromInventory in 1.10.64). The possessed object and the mount
	 * item are never deleted; otherwise operators may delete anything.
	 */
	bool CanDelete(const Item& item) const;
	void OnMoveItemInInventory(const GameMessages::MoveItemInInventory& msg);

	/**
	 * The inventory an item of this LOT may be moved to within inventory (its own inventory, or for a vault the
	 * vault type), as the client finds it (GetInventoryTypeForLOT / GetValueTypeForLOT).
	 * INVALID when the LOT has no vault.
	 */
	static eInventoryType GetInventoryTypeForMove(LOT lot, eInventoryType inventory);
	void OnMoveItemBetweenInventoryTypes(const GameMessages::MoveItemBetweenInventoryTypes& msg);
	// Answers the client at sysAddr with ResponseMoveItemBetweenInventoryTypes.
	void OnRequestMoveItemBetweenInventoryTypes(const GameMessages::RequestMoveItemBetweenInventoryTypes& msg, const SystemAddress& sysAddr);
	void OnClientItemConsumed(const GameMessages::ClientItemConsumed& msg);
	void OnUseNonEquipmentItem(const GameMessages::UseNonEquipmentItem& msg);
	void OnUpdateInventoryGroup(const GameMessages::UpdateInventoryGroup& msg);
	void OnUpdateInventoryGroupContents(const GameMessages::UpdateInventoryGroupContents& msg);

	// The messages a client sends to its player, registered on the player's inventory. A client's message is acted
	// on only when it is addressed to the player that sent it; server-internal sends have no sender to check.
	bool MsgEquipInventory(GameMessages::NetGameMsgEvent<GameMessages::EquipInventory>& event);
	bool MsgUnEquipInventory(GameMessages::NetGameMsgEvent<GameMessages::UnEquipInventory>& event);
	bool MsgRemoveItemFromInventory(GameMessages::NetGameMsgEvent<GameMessages::RemoveItemFromInventory>& event);
	// A script's GetInventoryItemInSlot: the item in that slot of that inventory
	bool MsgGetInventoryItemInSlot(GameMessages::GetInventoryItemInSlot& msg);
	// A script's GetInvItemCount: GetLotCount
	bool MsgGetInvItemCount(GameMessages::GetInvItemCount& msg);
	bool MsgAddItemToInventory(GameMessages::AddItemToInventory& msg);
	bool MsgGetInventorySize(GameMessages::GetInventorySize& msg);
	bool MsgGetEquippedItemInfo(GameMessages::GetEquippedItemInfo& msg);
	bool MsgMoveItemInInventory(GameMessages::NetGameMsgEvent<GameMessages::MoveItemInInventory>& event);
	bool MsgMoveItemBetweenInventoryTypes(GameMessages::NetGameMsgEvent<GameMessages::MoveItemBetweenInventoryTypes>& event);
	bool MsgRequestMoveItemBetweenInventoryTypes(GameMessages::NetGameMsgEvent<GameMessages::RequestMoveItemBetweenInventoryTypes>& event);
	bool MsgMoveInventoryBatch(GameMessages::NetGameMsgEvent<GameMessages::MoveInventoryBatch>& event);
	// MoveInventoryBatch (the client's inventory component takes it): bricks between BRICKS and BRICKS_IN_BBB while
	// building brick by brick. The client already took them out of srcBag; nothing else moves.
	void MoveBetweenBrickBags(const GameMessages::MoveInventoryBatch& move);
	bool MsgPushEquippedItemsState(GameMessages::NetGameMsgEvent<GameMessages::PushEquippedItemsState>& event);
	bool MsgPopEquippedItemsState(GameMessages::NetGameMsgEvent<GameMessages::PopEquippedItemsState>& event);
	bool MsgResyncEquipment(GameMessages::NetGameMsgEvent<GameMessages::ResyncEquipment>& event);
	bool MsgClientItemConsumed(GameMessages::NetGameMsgEvent<GameMessages::ClientItemConsumed>& event);
	bool MsgUseNonEquipmentItem(GameMessages::NetGameMsgEvent<GameMessages::UseNonEquipmentItem>& event);
	bool MsgSetConsumableItem(GameMessages::NetGameMsgEvent<GameMessages::SetConsumableItem>& event);
	bool MsgUpdateInventoryGroup(GameMessages::NetGameMsgEvent<GameMessages::UpdateInventoryGroup>& event);
	bool MsgUpdateInventoryGroupContents(GameMessages::NetGameMsgEvent<GameMessages::UpdateInventoryGroupContents>& event);
	// A client's PickupItem picks the loot up for the player's team (or the player alone); the same message sent
	// to a team member by the server picks it up for that member.
	bool MsgPickupItem(GameMessages::NetGameMsgEvent<GameMessages::PickupItem>& event);
	// A script asks whether the rocket just built (its subkey; every rocket of the assembly LOT without one) has the
	// part (its assemblyPartLOTs); the answer goes to the callback target as ModuleAssemblyDBDataToLua
	bool MsgCheckPlayerAssemblyForUniqueModuleByLOT(GameMessages::CheckPlayerAssemblyForUniqueModuleByLOT& msg);

	/**
	 * The player may pick this dropped item up (the server sent the client its drop). Players only.
	 */
	void AddDroppedLoot(const Loot::Info& info);

	/**
	 * Picks up an item the player was allowed to pick up: a powerup casts its skills and progresses its missions,
	 * anything else is added to the inventory. Nothing happens for an id that is not dropped loot for this player
	 * (picking the same item up twice gives it once).
	 */
	void PickupItem(const LWOOBJID& objectID);

	/**
	 * Forgets the dropped item when someone else on the team picked it up. A powerup stays (powerups may be picked
	 * up by every member). False when it was kept.
	 */
	bool ForgetDroppedLoot(const LWOOBJID& objectID);

	const std::map<LWOOBJID, Loot::Info>& GetDroppedLoot() const { return m_DroppedLoot; }

	/**
	 * The modular build (rocket or car) the player just built, an item in TEMP_MODELS, moves to their models.
	 * False when they have no such item.
	 */
	bool MoveModularBuildToModels(LOT templateID);

	/**
	 * Takes a modular build item of the player's apart: its parts come back, its saved build is deleted and one of
	 * the item is removed. False when they have no such item.
	 */
	bool DisassembleModularBuild(LWOOBJID modelID);

	~InventoryComponent() override;

private:
	// Equipping into one hand unequips the other hand's item when either of the two is two-handed
	void UnEquipOtherHand(const Item& item);
	/**
	 * The key is the inventory the group belongs to, the value maps' key is the id for the group.
	 * This is only used for bricks and model inventories.
	 */
	std::map<eInventoryType, std::vector<Group>> m_Groups{ { eInventoryType::BRICKS, {} }, { eInventoryType::MODELS, {} } };

	/**
	 * All the inventory this entity possesses
	 */
	std::map<eInventoryType, Inventory*> m_Inventories;

	/**
	 * The skills that this entity currently has active
	 */
	std::map<BehaviorSlot, uint32_t> m_Skills;

	// The items consumed last (ClientItemConsumed), newest last, as item ID and LOT
	std::deque<std::pair<LWOOBJID, LOT>> m_RecentlyConsumed;
	static constexpr size_t RECENTLY_CONSUMED_KEPT = 8;

	/**
	 * Cache of item sets this entity has encountered
	 */
	std::vector<ItemSet*> m_Itemsets;

	/**
	 * The LOTs we've checked all the item sets for (for cache reasons)
	 */
	std::vector<LOT> m_ItemSetsChecked;

	/**
	 * all the equipped items
	 */
	EquipmentMap m_Equipped;

	// The item objects alive (item ID), and the generation of each one's pending delete (a reuse cancels it)
	std::map<LWOOBJID, uint32_t> m_ItemObjects;
	uint32_t m_ItemObjectGeneration{};
	bool m_InventoryReady{};

	/**
	 * Clone of the equipped items before unequipping all of them
	 */
	EquipmentMap m_Pushed;

	/**
	 * Whether the equipped items are pushed (between PushEquippedItems and PopEquippedItems, e.g. in build mode).
	 * What is equipped then is temporary (the thinking hat, a carried model) and m_Pushed is what gets saved.
	 */
	bool m_HasPushed{};

	/**
	 * If the inventory has changed
	 */
	bool m_Dirty;

	/**
	 * The currently active consumable
	 */
	LOT m_Consumable;

	/**
	 * Items dropped for this player that they may still pick up, by the drop's object id. Not saved.
	 */
	std::map<LWOOBJID, Loot::Info> m_DroppedLoot;

	/**
	 * Currently has a car equipped
	 */
	bool hasCarEquipped = false;
	Entity* equippedCarEntity = nullptr;
	LWOOBJID previousPossessableID = LWOOBJID_EMPTY;
	LWOOBJID previousPossessorID = LWOOBJID_EMPTY;
	/**
	 * Creates all the proxy items (subitems) for a parent item
	 * @param parent the parent item to generate all the subitems for
	 * @return the proxy items (subitems) for a parent item
	 */
	std::vector<Item*> GenerateProxies(Item* parent);

	/**
	 * Finds all the proxy items in this inventory for a given parent item
	 * @param parent the parent to find proxy items for
	 * @return the proxy items for the parent
	 */
	std::vector<Item*> FindProxies(LWOOBJID parent);

	/**
	 * Returns true if the provided LWOOBJID is the parent of this Item.
	 * @param parent the parent item to check for proxies
	 * @return if the provided ID is a valid proxy item
	 */
	bool IsValidProxy(LWOOBJID parent);

	/**
	 * Returns if the provided ID is a valid proxy item (e.g. we have children for it)
	 * @param parent the parent item to check for
	 * @return if the provided ID is a valid proxy item
	 */
	bool IsParentValid(Item* root);

	/**
	 * Removes all the proxy items that have a dangling parent
	 */
	void CheckProxyIntegrity();

	/**
	 * Removes all the proxy items for a given parent from the inventory
	 * @param item the item to remove proxy items for
	 */
	void PurgeProxies(Item* item);

	/**
	 * Tells everyone an item was equipped or unequipped: ChangeObjectWorldState (ATTACHED / INVENTORY) on the item and
	 * the equip-<slot> / unequip-<slot> effect on the wearer, as live did
	 */
	void SendEquipState(const Item& item, bool equipped) const;

	/**
	 * Tells the player the item's equip skills (castOnType 1) ended: UncastSkill for each, as live did on unequip
	 */
	void SendUncastEquipSkills(const Item& item) const;

	void LoadGroupXml(const tinyxml2::XMLElement& groups);
	void UpdateGroupXml(tinyxml2::XMLElement& groups) const;
};

#endif

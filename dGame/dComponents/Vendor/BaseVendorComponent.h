#pragma once
#ifndef BASEVENDORCOMPONENT_H
#define BASEVENDORCOMPONENT_H

#include "CDClientManager.h"
#include "Component.h"
#include "Entity.h"
#include "GameMessages.h"
#include "RakNetTypes.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct RequestVendorStatusUpdate;
	struct BuyFromVendor;
	struct SellToVendor;
	struct BuybackFromVendor;
}

enum class eVendorTransactionResult : uint32_t;
class InventoryComponent;
class Item;

struct SoldItem {
	SoldItem(const LOT lot, const int32_t sortPriority) {
		this->lot = lot;
		this->sortPriority = sortPriority;
	};
	LOT lot = 0;
	int32_t sortPriority = 0;
};

/**
 * The base of the vendors, as the client's LWOBaseVendorComponent: vendor (16), donation vendor (100) and achievement
 * vendor (102) are built on it.
 */
class BaseVendorComponent : public Component {
public:
	BaseVendorComponent(Entity* parent, const int32_t componentID);

	void LoadDataFromTemplate() override;

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	bool OnRequestUse(GameMessages::RequestUseEvent& event);

	// The vendor's messages from a client: the window's requests, from a player who is at the vendor. Only the
	// entity's vendor (16) answers them, as the buy of an achievement vendor and of a property vendor is theirs.
	bool MsgRequestVendorStatusUpdate(GameMessages::NetGameMsgEvent<GameMessages::RequestVendorStatusUpdate>& event);
	bool MsgSellToVendor(GameMessages::NetGameMsgEvent<GameMessages::SellToVendor>& event);
	bool MsgBuybackFromVendor(GameMessages::NetGameMsgEvent<GameMessages::BuybackFromVendor>& event);

	// How far past its interaction distance a player may be from an object and still be at it: the distance is the
	// client's check when the player uses the object, and the player keeps moving while the window is open.
	static constexpr float AT_OBJECT_SLACK = 10.0f;

	// Whether the player is at the object (within its interaction distance and the slack)
	static bool IsPlayerAt(const Entity& player, const Entity& object);

	// Whether a client's message from sender may act on this vendor: sender is the player the client plays (a server send has none), at the vendor
	bool MayBeUsedBy(const Entity* sender) const;
	virtual void RefreshInventory(bool isCreation = false);
	void SetupConstants();
	bool SellsItem(const LOT item) const;
	float GetBuyScalar() const { return m_BuyScalar; }
	float GetSellScalar() const { return m_SellScalar; }
	void SetBuyScalar(const float value) { m_BuyScalar = value; }
	void SetSellScalar(const float value) { m_SellScalar = value; }
	const std::vector<SoldItem>& GetInventory() { return m_Inventory; }

	void SetHasMultiCostItems(const bool hasMultiCostItems) {
		if (m_HasMultiCostItems == hasMultiCostItems) return;
		m_HasMultiCostItems = hasMultiCostItems;
		m_DirtyVendor = true;
	}

	void SetHasStandardCostItems(const bool hasStandardCostItems) {
		if (m_HasStandardCostItems == hasStandardCostItems) return;
		m_HasStandardCostItems = hasStandardCostItems;
		m_DirtyVendor = true;
	}

	void Buy(Entity* buyer, LOT lot, uint32_t count);

	// Whether buyer meets the item's own requirements (reqPrecondition) for buying it. The vendor window checks them
	// in the vendor buy context and greys the item out without a tooltip (an unnamed function in LWOVendorComponent,
	// LWOItemComponent::StaticCheckUseRequirements).
	static bool MeetsBuyRequirements(Entity& buyer, const std::string& reqPrecondition);

	// SellToVendor / BuybackFromVendor from player (sent from sysAddr), for the item with object ID itemObjID.
	void SellToVendor(Entity& player, const SystemAddress& sysAddr, LWOOBJID itemObjID, int32_t count);
	void BuybackFromVendor(Entity& player, const SystemAddress& sysAddr, LWOOBJID itemObjID, int32_t count);

	// Sends this vendor's stock (VendorStatusUpdate) to sysAddr; UNASSIGNED_SYSTEM_ADDRESS broadcasts.
	void SendStatusUpdate(const SystemAddress& sysAddr, bool bUpdateOnly = false);

	// Sends a VendorTransactionResult targeting target to sysAddr only.
	static void SendTransactionResult(LWOOBJID target, const SystemAddress& sysAddr, eVendorTransactionResult result);

	// How many items the buyback inventory keeps (the vendor window's buyback page)
	static constexpr size_t BUYBACK_SIZE = 27;

	// Before count of sold go to the buyback inventory: drops the oldest buyback items while it is full and they need
	// a slot of their own.
	static void MakeRoomInBuyback(InventoryComponent& inventory, const Item& sold, uint32_t count);

	// Moves the buyback items up to slots 0, 1, ... in their order, telling the player of each one that moved
	static void CompactBuyback(InventoryComponent& inventory);

protected:
	// A player used the vendor (its window opens)
	virtual void OnUsedBy(Entity& user) {}

private:
	void HandleMrReeCameras();
	bool SetupItem(LOT item);
	float m_BuyScalar = 0.0f;
	float m_SellScalar = 0.0f;
	float m_RefreshTimeSeconds = 0.0f;
	uint32_t m_LootMatrixID = 0;
	std::vector<SoldItem> m_Inventory;
	bool m_DirtyVendor = false;
	bool m_HasStandardCostItems = false;
	bool m_HasMultiCostItems = false;
};

#endif // BASEVENDORCOMPONENT_H

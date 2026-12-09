#ifndef __ACHIEVEMENTVENDORCOMPONENT__H__
#define __ACHIEVEMENTVENDORCOMPONENT__H__

#include "BaseVendorComponent.h"
#include "eReplicaComponentType.h"
#include <set>
#include <map>

struct ObjectLoadState;
namespace GameMessages {
	struct BuyFromVendor;
}

class Entity;

class AchievementVendorComponent final : public BaseVendorComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::ACHIEVEMENT_VENDOR;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);
	AchievementVendorComponent(Entity* parent, const int32_t componentID);

	void LoadDataFromTemplate() override;
	
	void RefreshInventory(bool isCreation = false) override;
	bool SellsItem(Entity* buyer, const LOT lot);
	void Buy(Entity* buyer, LOT lot, uint32_t count);

	// A player buys an item: an achievement vendor on an object with no vendor (16) of its own
	bool MsgBuyFromVendor(GameMessages::NetGameMsgEvent<GameMessages::BuyFromVendor>& event);

private:
	std::map<LWOOBJID,std::set<LOT>> m_PlayerPurchasableItems;
};


#endif  //!__ACHIEVEMENTVENDORCOMPONENT__H__

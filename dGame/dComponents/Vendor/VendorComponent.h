#ifndef VENDORCOMPONENT_H
#define VENDORCOMPONENT_H

#include "BaseVendorComponent.h"

struct ObjectLoadState;
namespace GameMessages {
	struct BuyFromVendor;
}

/**
 * A vendor (16), as the client's LWOVendorComponent: a BaseVendorComponent.
 */
class VendorComponent final : public BaseVendorComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::VENDOR;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	VendorComponent(Entity* parent, const int32_t componentID);

	// A player buys an item (the vendor's buy comes first, then an achievement vendor's, then a property vendor's)
	bool MsgBuyFromVendor(GameMessages::NetGameMsgEvent<GameMessages::BuyFromVendor>& event);
};

#endif // VENDORCOMPONENT_H

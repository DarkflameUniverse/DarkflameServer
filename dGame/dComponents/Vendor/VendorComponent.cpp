#include "VendorComponent.h"
#include "Entity.h"
#include "ObjectLoadState.h"
#include "ProximityMonitorComponent.h"
#include "VendorMessages.h"

void VendorComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	const auto vendorID = state.GetComponentID(eReplicaComponentType::VENDOR);
	// The vendor allocators add a proximity monitor first when there is none
	if (vendorID > 0) {
		if (!entity.HasComponent(eReplicaComponentType::PROXIMITY_MONITOR)) entity.AddComponent<ProximityMonitorComponent>(-1);
		entity.AddComponent<VendorComponent>(vendorID);
	}
}

VendorComponent::VendorComponent(Entity* parent, const int32_t componentID) : BaseVendorComponent(parent, componentID) {
	RegisterMsg(&VendorComponent::MsgBuyFromVendor);
}

bool VendorComponent::MsgBuyFromVendor(GameMessages::NetGameMsgEvent<GameMessages::BuyFromVendor>& event) {
	if (!MayBeUsedBy(event.sender)) return false;
	Buy(event.sender, event.msg.item, event.msg.count);
	return true;
}

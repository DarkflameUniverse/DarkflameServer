#include "PropertyComponent.h"

#include "CDClientManager.h"
#include "CDPropertyTemplateTable.h"
#include "InventoryComponent.h"
#include "ObjectMessages.h"
#include "PropertyBounds.h"
#include "PropertyManagementComponent.h"
#include "dZoneManager.h"

PropertyComponent::PropertyComponent(Entity* const parentEntity, const int32_t componentID) noexcept : Component{ parentEntity, componentID } {
	RegisterMsg(&PropertyComponent::MsgCheckWithinBounds);
}

bool PropertyComponent::MsgCheckWithinBounds(GameMessages::CheckWithinBounds& msg) {
	const auto* const management = m_Parent->GetComponent<PropertyManagementComponent>();
	const auto owner = management ? management->GetOwnerId() : LWOOBJID_EMPTY;
	auto* const ownerEntity = management ? management->GetOwner() : nullptr;
	const auto* const ownerInventory = ownerEntity ? ownerEntity->GetComponent<InventoryComponent>() : nullptr;
	const auto mapID = Game::zoneManager->GetZoneID().GetMapID();
	const auto propertyTemplate = CDClientManager::GetTable<CDPropertyTemplateTable>()->GetByMapID(mapID);
	AnswerWithinBounds(msg, owner, ownerInventory, management ? management->GetPaths() : std::vector<NiPoint3>{}, propertyTemplate.maxBuildHeight);
	return true;
}

void PropertyComponent::AnswerWithinBounds(GameMessages::CheckWithinBounds& msg, const LWOOBJID owner, const InventoryComponent* const ownerInventory,
	const std::vector<NiPoint3>& border, const float maxBuildHeight) {
	// Only the owner's items (or the owner)
	const bool owned = owner != LWOOBJID_EMPTY &&
		(msg.requestingObj == owner || (ownerInventory && ownerInventory->FindItemById(msg.requestingObj)));
	if (!owned) {
		msg.bInBounds = false;
		msg.altMessage = OWN_PROPERTY_MESSAGE;
		return;
	}
	const auto result = PropertyBounds::CheckBoxAgainstPath(msg.point - msg.halfExtents, msg.point + msg.halfExtents, border,
		msg.bIncludeHeight, maxBuildHeight, &msg.fDistance);
	msg.bInBounds = result == PropertyBounds::Inside;
	msg.altMessage = BOUNDARY_MESSAGE;
}

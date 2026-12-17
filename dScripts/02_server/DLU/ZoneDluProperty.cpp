#include "ZoneDluProperty.h"

#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "MissionComponent.h"
#include "PropertyManagementComponent.h"
#include "dZoneManager.h"
#include "eMissionTaskType.h"

namespace {
	// The groups the properties' levels give their plaques
	constexpr const char* VENDOR_GROUP = "PropertyVendor";
	constexpr const char* PLAQUE_GROUP = "PropertyPlaque";
}

void ZoneDluProperty::SetGameVariables(Entity* self) {
	BasePropertyServer::SetGameVariables(self);
	self->SetVar<std::string>(PropertyPlaqueGroup, PLAQUE_GROUP);
	self->SetVar<std::string>(PropertyVendorGroup, VENDOR_GROUP);
}

LWOOBJID ZoneDluProperty::Owner() {
	const auto* const management = PropertyManagementComponent::Instance();
	return management ? management->GetOwnerId() : LWOOBJID_EMPTY;
}

void ZoneDluProperty::RemoveVendors() {
	for (auto* const plaque : Game::entityManager->GetEntitiesInGroup(VENDOR_GROUP)) {
		Game::entityManager->DestructEntity(plaque);
	}
}

void ZoneDluProperty::BasePlayerLoaded(Entity* self, Entity* player) {
	if (!player) return;
	const auto owner = Owner();
	self->SetVar<LWOOBJID>(PropertyOwnerVariable, owner);
	self->SetNetworkVar(PropertyOwnerIDVariable, owner);
	if (owner == LWOOBJID_EMPTY) {
		// The client's property script shows the vendor and hides the border
		self->SetNetworkVar(UnclaimedVariable, true);
		self->SetVar<LWOOBJID>(PlayerIDVariable, player->GetObjectID());
		return;
	}

	RemoveVendors();
	// Tells the client's property script who rents the property
	self->SetNetworkVar<std::string>(RenterVariable, std::to_string(owner));

	if (player->GetObjectID() == owner) return;
	auto* const missionComponent = player->GetComponent<MissionComponent>();
	if (missionComponent && PropertyManagementComponent::Instance()) {
		missionComponent->Progress(eMissionTaskType::VISIT_PROPERTY, Game::zoneManager->GetZoneID().GetMapID(), PropertyManagementComponent::Instance()->GetId());
	}
}

void ZoneDluProperty::BaseZonePropertyRented(Entity* self, Entity* player) const {
	if (!player) return;
	self->SetVar<LWOOBJID>(PropertyOwnerVariable, player->GetObjectID());
	self->SetNetworkVar(UnclaimedVariable, false);
	self->SetNetworkVar<std::string>(RenterVariable, std::to_string(player->GetObjectID()));
	RemoveVendors();
	self->AddTimer(BoundsVisOnTimer, 2);
}

void ZoneDluProperty::BaseTimerDone(Entity* self, const std::string& timerName) {
	// Only the border's animation: the base's other timers drive the maelstrom and the guard
	if (timerName == BoundsVisOnTimer) BasePropertyServer::BaseTimerDone(self, timerName);
}

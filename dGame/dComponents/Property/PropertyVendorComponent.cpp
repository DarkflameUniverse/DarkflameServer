#include "PropertyVendorComponent.h"
#include "ObjectMessages.h"

#include "PropertyMessages.h"
#include "VendorMessages.h"
#include "BaseVendorComponent.h"
#include "GameMessages.h"
#include "Character.h"
#include "EntityManager.h"
#include "dZoneManager.h"
#include "Game.h"
#include "Logger.h"
#include "PropertyManagementComponent.h"
#include "HeadspacePicker.h"
#include "CharacterComponent.h"
#include "UserManager.h"
#include "Mission.h"
#include "MissionComponent.h"

PropertyVendorComponent::PropertyVendorComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&PropertyVendorComponent::OnRequestUse);
	RegisterMsg(&PropertyVendorComponent::MsgQueryPropertyData);
	RegisterMsg(&PropertyVendorComponent::MsgBuyFromVendor);
}

uint32_t PropertyVendorComponent::GetRequiredMission() const {
	return m_Parent->GetVarAs<uint32_t>(u"property_required_mission");
}

bool PropertyVendorComponent::MayRent(Entity& player) const {
	const auto required = GetRequiredMission();
	if (required == 0) return true;

	const auto* const missions = player.GetComponent<MissionComponent>();
	const auto* const mission = missions ? missions->GetMission(required) : nullptr;
	// The client asks its list of finished missions: one that was completed and is repeated counts as well
	return mission != nullptr && (mission->IsComplete() || mission->GetCompletions() > 0);
}

bool PropertyVendorComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	if (event.msg.IsMissionChoice()) return false;
	auto* const originator = event.user;
	// LWOPropertyVendorComponent::onCheckUseRequirements: no use without the level's mission
	if (!MayRent(*originator)) return true;
	if (PropertyManagementComponent::Instance() == nullptr) return true;

	OnQueryPropertyData(originator, originator->GetSystemAddress());

	if (PropertyManagementComponent::Instance()->GetOwnerId() == LWOOBJID_EMPTY) {
		// A Headspace's vendor lets the player pick which Headspace first (this one comes first in the picker)
		if (IsHeadspaceVendor() && HeadspacePicker::Show(*originator, *m_Parent, Game::zoneManager->GetZoneID().GetMapID())) return true;

		LOG("Property vendor opening!");

		GameMessages::OpenPropertyVendor msg;
		msg.target = m_Parent->GetObjectID();
		msg.Send(originator->GetSystemAddress());

		return true;
	}
	return true;
}

bool PropertyVendorComponent::IsHeadspaceVendor() const {
	const auto* const property = PropertyManagementComponent::Instance();
	return property && property->GetHeadspaceVendor() == m_Parent->GetObjectID();
}

void PropertyVendorComponent::OnHeadspacePicked(Entity& player, const std::optional<LWOMAPID> chosen) {
	if (!chosen) return;
	const auto* const property = PropertyManagementComponent::Instance();
	if (!property || property->GetOwnerId() != LWOOBJID_EMPTY) return;

	if (*chosen == Game::zoneManager->GetZoneID().GetMapID()) {
		GameMessages::OpenPropertyVendor msg;
		msg.target = m_Parent->GetObjectID();
		msg.Send(player.GetSystemAddress());
		return;
	}

	const auto* const character = player.GetCharacter();
	const auto* const characterComponent = player.GetComponent<CharacterComponent>();
	if (!character || !characterComponent) return;
	characterComponent->SendToZone(*chosen, character->GetPropertyCloneID());
}

void PropertyVendorComponent::OnQueryPropertyData(Entity* originator, const SystemAddress& sysAddr) {
	if (PropertyManagementComponent::Instance() == nullptr) return;

	PropertyManagementComponent::Instance()->OnQueryPropertyData(originator, sysAddr, m_Parent->GetObjectID());
}

bool PropertyVendorComponent::MsgQueryPropertyData(GameMessages::NetGameMsgEvent<GameMessages::QueryPropertyData>& event) {
	if (!event.sender) return false;
	LOG("Entity (%i) requesting data", m_Parent->GetLOT());
	OnQueryPropertyData(event.sender, event.sysAddr);
	return true;
}

bool PropertyVendorComponent::MsgBuyFromVendor(GameMessages::NetGameMsgEvent<GameMessages::BuyFromVendor>& event) {
	if (m_Parent->HasComponent(eReplicaComponentType::VENDOR) || m_Parent->HasComponent(eReplicaComponentType::ACHIEVEMENT_VENDOR)) return false;
	if (!event.sender || !BaseVendorComponent::IsPlayerAt(*event.sender, *m_Parent)) return false;
	OnBuyFromVendor(event.sender, event.msg.confirmed, event.msg.item, event.msg.count);
	return true;
}

void PropertyVendorComponent::OnBuyFromVendor(Entity* originator, const bool confirmed, const LOT lot, const uint32_t count) {
	if (!MayRent(*originator)) {
		LOG("Player %llu rents a property without mission %u", originator->GetObjectID(), GetRequiredMission());
		GameMessages::PropertyRentalResponse refused;
		refused.target = m_Parent->GetObjectID();
		refused.code = RENTAL_MISSING_ACHIEVEMENT;
		refused.Send(originator->GetSystemAddress());
		return;
	}

	if (PropertyManagementComponent::Instance() == nullptr) return;

	if (PropertyManagementComponent::Instance()->Claim(originator->GetObjectID()) == false) {
		LOG("FAILED TO CLAIM PROPERTY.  PLAYER ID IS %llu", originator->GetObjectID());
		return;
	}

	GameMessages::PropertyRentalResponse msg;
	msg.target = m_Parent->GetObjectID();
	msg.cloneid = 0;
	msg.code = 0;
	msg.propertyID = 0;
	msg.rentdue = 0;
	msg.Send(originator->GetSystemAddress());

	auto* controller = Game::zoneManager->GetZoneControlObject();

	controller->OnFireEventServerSide(m_Parent, "propertyRented");

	PropertyManagementComponent::Instance()->SetOwner(originator);

	PropertyManagementComponent::Instance()->OnQueryPropertyData(originator, originator->GetSystemAddress());

	LOG("Fired event; (%d) (%i) (%i)", confirmed, lot, count);
}


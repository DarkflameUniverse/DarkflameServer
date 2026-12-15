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
#include "PropertyRent.h"
#include "CharacterComponent.h"
#include "UserManager.h"
#include "PropertyTemplateRules.h"
#include "CDPropertyTemplateTable.h"
#include "CDClientManager.h"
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
	const auto* const missions = player.GetComponent<MissionComponent>();
	const auto finished = [missions](const uint32_t required) {
		const auto* const mission = missions ? missions->GetMission(required) : nullptr;
		// The client asks its list of finished missions: one that was completed and is repeated counts as well
		return mission != nullptr && (mission->IsComplete() || mission->GetCompletions() > 0);
	};

	const auto required = GetRequiredMission();
	if (required != 0 && !finished(required)) return false;

	// The property's builder achievement (PropertyTemplate achievementRequired), which the vendor shows
	const auto mapId = Game::zoneManager->GetZoneID().GetMapID();
	const auto achievement = PropertyTemplateRules::AchievementMission(CDClientManager::GetTable<CDPropertyTemplateTable>()->GetByMapID(mapId).achievementRequired);
	return !achievement || finished(*achievement);
}

bool PropertyVendorComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	if (event.msg.IsMissionChoice()) return false;
	auto* const originator = event.user;
	// LWOPropertyVendorComponent::onCheckUseRequirements: no use without the level's mission
	if (!MayRent(*originator)) return true;
	if (PropertyManagementComponent::Instance() == nullptr) return true;

	OnQueryPropertyData(originator, originator->GetSystemAddress());

	if (PropertyManagementComponent::Instance()->GetOwnerId() == LWOOBJID_EMPTY) {
		LOG("Property vendor opening!");

		GameMessages::OpenPropertyVendor msg;
		msg.target = m_Parent->GetObjectID();
		msg.Send(originator->GetSystemAddress());

		return true;
	}
	return true;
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
		LOG("Player %llu rents a property without its required mission or builder achievement", originator->GetObjectID());
		GameMessages::PropertyRentalResponse refused;
		refused.target = m_Parent->GetObjectID();
		refused.code = RENTAL_MISSING_ACHIEVEMENT;
		refused.Send(originator->GetSystemAddress());
		return;
	}

	if (PropertyManagementComponent::Instance() == nullptr) return;

	// The first rent is paid when the property is rented
	const auto* const characterComponent = originator->GetComponent<CharacterComponent>();
	const auto mapId = Game::zoneManager->GetZoneID().GetMapID();
	const auto cost = PropertyRent::DecideClaim(mapId, characterComponent ? characterComponent->GetCoins() : 0);
	if (cost.outcome == PropertyRentRules::eOutcome::UNPAID) {
		LOG("Player %llu can't pay the rent of %lld coins to rent property %u", originator->GetObjectID(), PropertyRent::RateFor(mapId)->price, mapId);
		GameMessages::PropertyRentalResponse refused;
		refused.target = m_Parent->GetObjectID();
		refused.code = RENTAL_CANT_AFFORD;
		refused.Send(originator->GetSystemAddress());
		return;
	}

	if (PropertyManagementComponent::Instance()->Claim(originator->GetObjectID()) == false) {
		LOG("FAILED TO CLAIM PROPERTY.  PLAYER ID IS %llu", originator->GetObjectID());
		return;
	}

	PropertyRent::ApplyClaim(*originator, PropertyManagementComponent::Instance()->GetId(), mapId, "", cost);

	GameMessages::PropertyRentalResponse msg;
	msg.target = m_Parent->GetObjectID();
	msg.cloneid = 0;
	msg.code = 0;
	msg.propertyID = 0;
	// The new due date, UTC seconds (0 for a free property)
	msg.rentdue = cost.outcome == PropertyRentRules::eOutcome::PAID ? cost.newDue : 0;
	msg.Send(originator->GetSystemAddress());

	auto* controller = Game::zoneManager->GetZoneControlObject();

	if (controller) controller->OnFireEventServerSide(m_Parent, "propertyRented");

	PropertyManagementComponent::Instance()->SetOwner(originator);

	PropertyManagementComponent::Instance()->OnQueryPropertyData(originator, originator->GetSystemAddress());

	LOG("Fired event; (%d) (%i) (%i)", confirmed, lot, count);
}


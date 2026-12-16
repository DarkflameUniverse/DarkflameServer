#include "AchievementVendorComponent.h"
#include "MissionComponent.h"
#include "InventoryComponent.h"
#include "eMissionState.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "eVendorTransactionResult.h"
#include "CheatDetection.h"
#include "Logger.h"
#include "Game.h"
#include "VendorPricing.h"
#include "UserManager.h"
#include "CDMissionsTable.h"
#include "Entity.h"
#include "ObjectLoadState.h"
#include "ProximityMonitorComponent.h"
#include "VendorMessages.h"

AchievementVendorComponent::AchievementVendorComponent(Entity* parent, const int32_t componentID) : BaseVendorComponent(parent, componentID) {
	RegisterMsg(&AchievementVendorComponent::MsgBuyFromVendor);
}

bool AchievementVendorComponent::MsgBuyFromVendor(GameMessages::NetGameMsgEvent<GameMessages::BuyFromVendor>& event) {
	if (m_Parent->HasComponent(eReplicaComponentType::VENDOR)) return false;
	if (!MayBeUsedBy(event.sender)) return false;
	Buy(event.sender, event.msg.item, event.msg.count);
	return true;
}

// The base vendor's template load, then the achievement vendor's stock
void AchievementVendorComponent::LoadDataFromTemplate() {
	BaseVendorComponent::LoadDataFromTemplate();
	RefreshInventory(true);
};

bool AchievementVendorComponent::SellsItem(Entity* buyer, const LOT lot) {
	auto* missionComponent = buyer->GetComponent<MissionComponent>();
	if (!missionComponent) return false;

	if (m_PlayerPurchasableItems[buyer->GetObjectID()].contains(lot)) {
		return true;
	}

	CDMissionsTable* missionsTable = CDClientManager::GetTable<CDMissionsTable>();
	const auto missions = missionsTable->GetMissionsForReward(lot);
	for (const auto mission : missions) {
		if (missionComponent->GetMissionState(mission) == eMissionState::COMPLETE) {
			m_PlayerPurchasableItems[buyer->GetObjectID()].insert(lot);
			return true;
		}
	}
	return false;
}

void AchievementVendorComponent::Buy(Entity* buyer, LOT lot, uint32_t count) {
	if (!VendorPricing::IsValidBuyCount(count)) {
		LOG("Player %llu tried to buy %u of item %i from vendor %i", buyer->GetObjectID(), count, lot, m_Parent->GetLOT());
		GameMessages::VendorTransactionResult(buyer->GetObjectID(), eVendorTransactionResult::PURCHASE_FAIL).SendToClient(buyer->GetSystemAddress());
		return;
	}

	// get the item Comp from the item LOT
	CDComponentsRegistryTable* compRegistryTable = CDClientManager::GetTable<CDComponentsRegistryTable>();
	CDItemComponentTable* itemComponentTable = CDClientManager::GetTable<CDItemComponentTable>();
	int itemCompID = compRegistryTable->GetByIDAndType(lot, eReplicaComponentType::ITEM);
	CDItemComponent itemComp = itemComponentTable->GetItemComponentByID(itemCompID);
	uint32_t costLOT = itemComp.commendationLOT;

	if (costLOT == -1 || !SellsItem(buyer, lot)) {
		auto* user = UserManager::Instance()->GetUser(buyer->GetSystemAddress());
		CheatDetection::ReportCheat(user, buyer->GetSystemAddress(), "Attempted to buy item %i from achievement vendor %i that is not purchasable", lot, m_Parent->GetLOT());
		GameMessages::VendorTransactionResult(buyer->GetObjectID(), eVendorTransactionResult::PURCHASE_FAIL).SendToClient(buyer->GetSystemAddress());
		return;
	}

	auto* inventoryComponent = buyer->GetComponent<InventoryComponent>();
	if (!inventoryComponent || !MeetsBuyRequirements(*buyer, itemComp.reqPrecondition)) {
		GameMessages::VendorTransactionResult(buyer->GetObjectID(), eVendorTransactionResult::PURCHASE_FAIL).SendToClient(buyer->GetSystemAddress());
		return;
	}

	if (costLOT == 13763) { // Faction Token Proxy
		auto* missionComponent = buyer->GetComponent<MissionComponent>();
		if (!missionComponent) return;

		if (missionComponent->GetMissionState(545) == eMissionState::COMPLETE) costLOT = 8318; // "Assembly Token"
		if (missionComponent->GetMissionState(556) == eMissionState::COMPLETE) costLOT = 8321; // "Venture League Token"
		if (missionComponent->GetMissionState(567) == eMissionState::COMPLETE) costLOT = 8319; // "Sentinels Token"
		if (missionComponent->GetMissionState(578) == eMissionState::COMPLETE) costLOT = 8320; // "Paradox Token"
	}

	const uint64_t altCurrencyCost = static_cast<uint64_t>(itemComp.commendationCost) * count;
	if (inventoryComponent->GetLotCount(costLOT) < altCurrencyCost || !inventoryComponent->RemoveItem(costLOT, static_cast<uint32_t>(altCurrencyCost), eInventoryType::ALL)) {
		GameMessages::VendorTransactionResult(buyer->GetObjectID(), eVendorTransactionResult::PURCHASE_FAIL).SendToClient(buyer->GetSystemAddress());
		return;
	}

	inventoryComponent->AddItem(lot, count, eLootSourceType::VENDOR);
	GameMessages::VendorTransactionResult(buyer->GetObjectID(), eVendorTransactionResult::PURCHASE_SUCCESS).SendToClient(buyer->GetSystemAddress());

}

void AchievementVendorComponent::RefreshInventory(bool isCreation) {
	SetHasStandardCostItems(true);
	Game::entityManager->SerializeEntity(m_Parent);
}

void AchievementVendorComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	const auto achievementVendorID = state.GetComponentID(eReplicaComponentType::ACHIEVEMENT_VENDOR, -1);
	if (achievementVendorID > -1) {
		if (!entity.HasComponent(eReplicaComponentType::PROXIMITY_MONITOR)) entity.AddComponent<ProximityMonitorComponent>(-1);
		entity.AddComponent<AchievementVendorComponent>(achievementVendorID);
	}
}

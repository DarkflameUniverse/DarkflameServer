#include "NjScrollChestServer.h"
#include "InventoryComponent.h"

void NjScrollChestServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NjScrollChestServer::OnUse>();
}

void NjScrollChestServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	const auto keyLOT = self->GetVar<LOT>(u"KeyNum");
	const auto rewardItemLOT = self->GetVar<LOT>(u"openItemID");

	auto* playerInventory = user->GetComponent<InventoryComponent>();
	if (playerInventory != nullptr && playerInventory->GetLotCount(keyLOT) == 1) {

		// Check for the key and remove
		playerInventory->RemoveItem(keyLOT, 1, eInventoryType::ALL);

		// Reward the player with the item set
		playerInventory->AddItem(rewardItemLOT, 1, eLootSourceType::NONE);
	}
}

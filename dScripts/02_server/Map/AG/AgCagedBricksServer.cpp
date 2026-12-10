#include "AgCagedBricksServer.h"
#include "FlagComponent.h"
#include "InventoryComponent.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "Character.h"
#include "EntityManager.h"
#include "eReplicaComponentType.h"
#include "ePlayerFlag.h"

void AgCagedBricksServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgCagedBricksServer::OnUse>();
}

void AgCagedBricksServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	//Tell the client to spawn the baby spiderling:
	auto spooders = Game::entityManager->GetEntitiesInGroup("cagedSpider");
	for (auto spodder : spooders) {
		GameMessages::FireEventClientSide(spodder->GetObjectID(), u"toggle", LWOOBJID_EMPTY, user->GetObjectID()).SendToClient(user->GetSystemAddress());
	}

	//Set the flag & mission status:
	auto* const flagComponent = user->GetComponent<FlagComponent>();

	if (!flagComponent) return;

	flagComponent->SetFlag(ePlayerFlag::CAGED_SPIDER, true);

	//Remove the maelstrom cube:
	auto inv = static_cast<InventoryComponent*>(user->GetComponent(eReplicaComponentType::INVENTORY));

	if (inv) {
		inv->RemoveItem(14553, 1, eInventoryType::ALL);
	}
}

#include "FvDragonInstanceServer.h"
#include "EntityManager.h"

#include "Entity.h"
#include "DestroyableComponent.h"

void FvDragonInstanceServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvDragonInstanceServer::OnPlayerLoaded>();
}

void FvDragonInstanceServer::OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event) {
	[[maybe_unused]] Entity* player = event.sender;
	auto* const destComp = player->GetComponent<DestroyableComponent>();
	if (destComp) {
		destComp->SetHealth(destComp->GetMaxHealth());
		destComp->SetArmor(destComp->GetMaxArmor());
		destComp->SetImagination(destComp->GetMaxImagination());
		Game::entityManager->SerializeEntity(player);
	}
}

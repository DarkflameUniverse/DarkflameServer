#include "NjDragonEmblemChestServer.h"
#include "FlagComponent.h"
#include "Character.h"
#include "EntityInfo.h"
#include "Loot.h"
#include "Entity.h"
#include "DestroyableComponent.h"
#include "ePlayerFlag.h"

void NjDragonEmblemChestServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NjDragonEmblemChestServer::OnUse>();
}

void NjDragonEmblemChestServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* const flagComponent = user->GetComponent<FlagComponent>();
	if (flagComponent != nullptr) {
		flagComponent->SetFlag(ePlayerFlag::NJ_WU_SHOW_DAILY_CHEST, false);
	}

	auto* destroyable = self->GetComponent<DestroyableComponent>();
	if (destroyable != nullptr) {
		Loot::DropLoot(user, self->GetObjectID(), destroyable->GetLootMatrixID(), 0, 0);
	}
}

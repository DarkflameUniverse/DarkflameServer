#include "TreasureChestDragonServer.h"
#include "ScriptedActivityComponent.h"
#include "TeamsComponent.h"
#include "EntityManager.h"
#include "Loot.h"

void TreasureChestDragonServer::OnStartup(Entity* self) {

}

void TreasureChestDragonServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&TreasureChestDragonServer::OnUse>();
}

void TreasureChestDragonServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	if (self->GetVar<bool>(u"bUsed")) {
		return;
	}

	self->SetVar<bool>(u"bUsed", true);

	auto* scriptedActivityComponent = self->GetComponent<ScriptedActivityComponent>();

	if (scriptedActivityComponent == nullptr) {
		return;
	}
	
	const auto* const team = TeamsComponent::GetTeam(user);
	
	Loot::DropActivityLoot(user, self->GetObjectID(), scriptedActivityComponent->GetActivityID(), team ? team->GetMembers().size() : 1);

	self->Smash(self->GetObjectID());
}

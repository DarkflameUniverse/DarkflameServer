#include "FvNinjaGuard.h"
#include "GameMessages.h"
#include "MissionComponent.h"
#include "RenderComponent.h"
#include "EntityManager.h"

void FvNinjaGuard::OnStartup(Entity* self) {
	// Both guards are found through their group, as in the original script
	self->AddToGroup("ninjaguard");
}

void FvNinjaGuard::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvNinjaGuard::OnEmoteReceived>();
}

void FvNinjaGuard::OnEmoteReceived(Entity* self, GameMessages::EmoteReceived& msg) {
	[[maybe_unused]] const int32_t emote = msg.emoteID;
	[[maybe_unused]] Entity* target = Game::entityManager->GetEntity(msg.senderID);
	if (emote != 392) {
		RenderComponent::PlayAnimation(self, u"no");

		return;
	}

	RenderComponent::PlayAnimation(self, u"scared");

	// The guards of the other kind laugh
	const LOT laughingLot = self->GetLOT() == 7412 ? 11128 : self->GetLOT() == 11128 ? 7412 : LOT_NULL;
	const auto* const laugh = self->GetLOT() == 7412 ? u"laugh_rt" : u"laugh_lt";
	if (laughingLot == LOT_NULL) return;
	for (auto* const guard : Game::entityManager->GetEntitiesInGroup("ninjaguard")) {
		if (guard->GetLOT() == laughingLot) RenderComponent::PlayAnimation(guard, laugh);
	}
}

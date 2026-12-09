#include "AgSalutingNpcs.h"
#include "EntityManager.h"
#include "RenderComponent.h"

void AgSalutingNpcs::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgSalutingNpcs::OnEmoteReceived>();
}

void AgSalutingNpcs::OnEmoteReceived(Entity* self, GameMessages::EmoteReceived& msg) {
	[[maybe_unused]] const int32_t emote = msg.emoteID;
	[[maybe_unused]] Entity* target = Game::entityManager->GetEntity(msg.senderID);
	if (emote != 356) {
		return;
	}

	RenderComponent::PlayAnimation(self, u"salutePlayer");
}

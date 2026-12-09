#include "NpcNpJetpackGuy.h"

#include "Entity.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

void NpcNpJetpackGuy::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NpcNpJetpackGuy::OnUse>();
}

void NpcNpJetpackGuy::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	// No effect ID, the client plays the object's own effect of this type.
	GameMessages::PlayFXEffect(self->GetObjectID(), -1, u"launch", "").Send(UNASSIGNED_SYSTEM_ADDRESS);
}

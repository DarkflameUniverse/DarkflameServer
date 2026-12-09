#include "BaseInteractDropLootServer.h"
#include "Loot.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

void BaseInteractDropLootServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&BaseInteractDropLootServer::OnUse>();
}

void BaseInteractDropLootServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	BaseUse(self, user);
}

void BaseInteractDropLootServer::BaseUse(Entity* self, Entity* user) {
	auto cooldownTime = self->GetVar<float>(u"cooldownTime");
	if (cooldownTime == 0) cooldownTime = 5;

	uint32_t lootMatrix = self->GetVar<int32_t>(u"UseLootMatrix");
	if (lootMatrix == 0) lootMatrix = self->GetVar<int32_t>(u"smashable_loot_matrix");
	if (lootMatrix == 0) lootMatrix = 715;

	auto useSound = self->GetVar<std::string>(u"sound1");

	if (!useSound.empty()) {
		GameMessages::PlayNDAudioEmitter(self->GetObjectID(), useSound).Send(UNASSIGNED_SYSTEM_ADDRESS);
	}

	self->SetNetworkVar(u"bInUse", true);

	Loot::DropLoot(user, self->GetObjectID(), lootMatrix, 0, 0);

	self->AddCallbackTimer(cooldownTime, [this, self]() {
		self->SetNetworkVar(u"bInUse", false);
		});
}

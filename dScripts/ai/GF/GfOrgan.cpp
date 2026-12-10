#include "GfOrgan.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "RenderComponent.h"

void GfOrgan::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GfOrgan::OnUse>();
	registrar.Register<&GfOrgan::OnTimerDone>();
}

void GfOrgan::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	// In use for 5 s after a tune: a network variable, as the original script (the client's organ script reads it)
	if (self->GetNetworkVar<bool>(u"bIsInUse")) return;

	GameMessages::PlayNDAudioEmitter(self->GetObjectID(), "{15d5f8bd-139a-4c31-8904-970c480cd70f}").Send(UNASSIGNED_SYSTEM_ADDRESS);
	self->SetNetworkVar<bool>(u"bIsInUse", true);
	self->AddTimer("reset", 5.0f);

	RenderComponent::PlayAnimation(user, u"jig");
}

void GfOrgan::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "reset") {
		self->SetNetworkVar<bool>(u"bIsInUse", false);
	}
}

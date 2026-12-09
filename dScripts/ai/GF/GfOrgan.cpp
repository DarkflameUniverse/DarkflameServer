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
	if (self->GetBoolean(u"bIsInUse")) {
		m_canUse = false;
		return;
	}

	GameMessages::PlayNDAudioEmitter(self->GetObjectID(), "{15d5f8bd-139a-4c31-8904-970c480cd70f}").Send(UNASSIGNED_SYSTEM_ADDRESS);
	self->SetBoolean(u"bIsInUse", true);
	self->AddTimer("reset", 5.0f);

	RenderComponent::PlayAnimation(user, u"jig");
}

void GfOrgan::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "reset") {
		self->SetBoolean(u"bIsInUse", false);
	}
}

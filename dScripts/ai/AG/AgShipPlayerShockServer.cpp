#include "AgShipPlayerShockServer.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "CombatMessages.h"
#include "ObjectMessages.h"
#include "RenderComponent.h"
#include "Entity.h"
#include "eTerminateType.h"

void AgShipPlayerShockServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgShipPlayerShockServer::OnUse>();
	registrar.Register<&AgShipPlayerShockServer::OnTimerDone>();
}

void AgShipPlayerShockServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	GameMessages::TerminateInteraction(user->GetObjectID(), eTerminateType::FROM_INTERACTION, self->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);
	// Sparking ignores uses until the sparks stop (this console's "bActive" self variable, as the original script)
	if (self->GetVar<bool>(u"bActive")) {
		return;
	}
	self->SetVar<bool>(u"bActive", true);
	RenderComponent::PlayAnimation(user, shockAnim);
	GameMessages::Knockback knockback;
	knockback.target = user->GetObjectID();
	knockback.Caster = self->GetObjectID();
	knockback.Originator = self->GetObjectID();
	knockback.vector = NiPoint3(-20, 10, -20);
	knockback.Send(UNASSIGNED_SYSTEM_ADDRESS);

	GameMessages::PlayFXEffect(self->GetObjectID(), 1430, u"create", "console_sparks").Send(UNASSIGNED_SYSTEM_ADDRESS);
	self->AddTimer("FXTime", fxTime);
}

void AgShipPlayerShockServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	GameMessages::StopFXEffect(self->GetObjectID(), true, "console_sparks").Send(UNASSIGNED_SYSTEM_ADDRESS);
	self->SetVar<bool>(u"bActive", false);
}

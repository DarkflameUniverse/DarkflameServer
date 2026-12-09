#include "FlameJetServer.h"
#include "GeneralUtils.h"
#include "SkillComponent.h"
#include "GameMessages.h"
#include "CombatMessages.h"

void FlameJetServer::OnStartup(Entity* self) {
	if (self->GetVar<bool>(u"NotActive")) {
		return;
	}

	self->SetNetworkVar<bool>(u"FlameOn", true);
}

void FlameJetServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FlameJetServer::OnCollisionPhantom>();
	registrar.Register<&FlameJetServer::OnFireEventServerSide>();
}

void FlameJetServer::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	[[maybe_unused]] Entity* target = msg.other;
	if (!target->IsPlayer()) {
		return;
	}

	if (!self->GetNetworkVar<bool>(u"FlameOn")) {
		return;
	}

	auto* skillComponent = target->GetComponent<SkillComponent>();

	if (skillComponent == nullptr) {
		return;
	}

	skillComponent->CalculateBehavior(726, 11723, target->GetObjectID(), true);

	auto dir = QuatUtils::Forward(target->GetRotation());

	dir.y = 25;
	dir.x = -dir.x * 15;
	dir.z = -dir.z * 15;

	GameMessages::Knockback knockback;
	knockback.target = target->GetObjectID();
	knockback.Caster = self->GetObjectID();
	knockback.Originator = self->GetObjectID();
	knockback.iKnockBackTimeMS = 1000;
	knockback.vector = dir;
	knockback.Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void FlameJetServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	LOG("Event: %s", args.c_str());

	// To work with spinners: their events turn the flame off (name_deactivated_event, the Fire Temple's flamesoff)
	// or on (name_activated_event)
	if (self->HasVar(u"name_deactivated_event") && args == self->GetVarAsString(u"name_deactivated_event")) {
		self->SetNetworkVar<bool>(u"FlameOn", false);
	} else if (self->HasVar(u"name_activated_event") && args == self->GetVarAsString(u"name_activated_event")) {
		self->SetNetworkVar<bool>(u"FlameOn", true);
	} else if (args == "OnActivated") {
		self->SetNetworkVar<bool>(u"FlameOn", false);
	} else if (args == "OnDectivated") {
		self->SetNetworkVar<bool>(u"FlameOn", true);
	}
}

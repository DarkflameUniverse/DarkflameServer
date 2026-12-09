#include "AmSkullkinDrillStand.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "CombatMessages.h"
#include "dpEntity.h"
#include "Entity.h"
#include "RenderComponent.h"

void AmSkullkinDrillStand::OnStartup(Entity* self) {
	self->SetVar(u"bActive", true);

	self->SetProximityRadius(new dpEntity(self->GetObjectID(), { 6, 14, 6 }), "knockback");
}

void AmSkullkinDrillStand::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AmSkullkinDrillStand::OnNotifyObject>();
	registrar.Register<&AmSkullkinDrillStand::OnProximityUpdate>();
}

void AmSkullkinDrillStand::OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] const std::string& name = GeneralUtils::UTF16ToWTF8(event.msg.name);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;

}

void AmSkullkinDrillStand::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (!self->GetVar<bool>(u"bActive")) {
		return;
	}

	if (!entering->IsPlayer() || status != "ENTER" || name != "knockback") {
		return;
	}

	auto myPos = self->GetPosition();

	auto objPos = entering->GetPosition();

	NiPoint3 newVec = { (objPos.x - myPos.x) * 4.5f, 15, (objPos.z - myPos.z) * 4.5f };

	GameMessages::Knockback knockback;
	knockback.target = entering->GetObjectID();
	knockback.Caster = self->GetObjectID();
	knockback.Originator = self->GetObjectID();
	knockback.vector = newVec;
	knockback.Send(UNASSIGNED_SYSTEM_ADDRESS);

	GameMessages::PlayFXEffect(entering->GetObjectID(), 1378, u"create", "pushBack").Send(UNASSIGNED_SYSTEM_ADDRESS);

	RenderComponent::PlayAnimation(entering, u"knockback-recovery");
}

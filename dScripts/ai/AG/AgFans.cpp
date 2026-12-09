#include "AgFans.h"
#include "GeneralUtils.h"

#include "EntityManager.h"
#include "GameMessages.h"
#include "PhantomPhysicsComponent.h"
#include "RenderComponent.h"
#include "eReplicaComponentType.h"
#include "RenderComponent.h"
#include "Entity.h"

void AgFans::OnStartup(Entity* self) {
	self->SetVar<bool>(u"alive", true);
	self->SetVar<bool>(u"on", false);

	ToggleFX(self, false);

	auto* renderComponent = static_cast<RenderComponent*>(self->GetComponent(eReplicaComponentType::RENDER));

	if (renderComponent == nullptr) {
		return;
	}

	renderComponent->PlayEffect(495, u"fanOn", "fanOn");
}

void AgFans::ToggleFX(Entity* self, bool hit) {
	const auto groups = self->GetGroups();
	std::string fanGroup = groups.empty() ? "" : groups[0];
	const auto fanVolumes = Game::entityManager->GetEntitiesInGroup(fanGroup);
	const auto fxObjs = Game::entityManager->GetEntitiesInGroup(fanGroup + "fx");
	auto* const fxObj = fxObjs.empty() ? nullptr : fxObjs[0];

	auto* renderComponent = static_cast<RenderComponent*>(self->GetComponent(eReplicaComponentType::RENDER));

	if (renderComponent == nullptr) {
		return;
	}

	if (fanVolumes.size() == 0 || !self->GetVar<bool>(u"alive")) return;

	if (self->GetVar<bool>(u"on")) {
		RenderComponent::PlayAnimation(self, u"fan-off");

		renderComponent->StopEffect("fanOn");
		self->SetVar<bool>(u"on", false);

		for (Entity* volume : fanVolumes) {
			PhantomPhysicsComponent* volumePhys = static_cast<PhantomPhysicsComponent*>(volume->GetComponent(eReplicaComponentType::PHANTOM_PHYSICS));
			if (!volumePhys) continue;
			volumePhys->SetPhysicsEffectActive(false);
			Game::entityManager->SerializeEntity(volume);
			if (!hit) {
				if (fxObj) RenderComponent::PlayAnimation(fxObj, u"trigger");
			}
		}
	} else if (!self->GetVar<bool>(u"on") && self->GetVar<bool>(u"alive")) {
		RenderComponent::PlayAnimation(self, u"fan-on");

		renderComponent->PlayEffect(495, u"fanOn", "fanOn");
		self->SetVar<bool>(u"on", true);

		for (Entity* volume : fanVolumes) {
			PhantomPhysicsComponent* volumePhys = static_cast<PhantomPhysicsComponent*>(volume->GetComponent(eReplicaComponentType::PHANTOM_PHYSICS));
			if (!volumePhys) continue;
			volumePhys->SetPhysicsEffectActive(true);
			Game::entityManager->SerializeEntity(volume);
			if (!hit) {
				if (fxObj) RenderComponent::PlayAnimation(fxObj, u"idle");
			}
		}
	}
}

void AgFans::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgFans::OnFireEventServerSide>();
	registrar.Register<&AgFans::OnDie>();
}

void AgFans::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	if (args.length() == 0 || !self->GetVar<bool>(u"alive")) return;

	if ((args == "turnOn" && self->GetVar<bool>(u"on")) || (args == "turnOff" && !self->GetVar<bool>(u"on"))) return;
	ToggleFX(self, false);
}

void AgFans::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	if (self->GetVar<bool>(u"on")) {
		ToggleFX(self, true);
	}
	self->SetVar<bool>(u"alive", false);
}

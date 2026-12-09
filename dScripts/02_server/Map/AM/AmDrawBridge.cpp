#include "AmDrawBridge.h"
#include "GeneralUtils.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "SimplePhysicsComponent.h"
#include "eTerminateType.h"

void AmDrawBridge::OnStartup(Entity* self) {
	self->SetNetworkVar(u"InUse", false);
	self->SetVar(u"BridgeDown", false);
}

void AmDrawBridge::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AmDrawBridge::OnUse>();
	registrar.Register<&AmDrawBridge::OnTimerDone>();
	registrar.Register<&AmDrawBridge::OnNotifyObject>();
}

void AmDrawBridge::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* bridge = GetBridge(self);

	if (bridge == nullptr) {
		return;
	}

	if (!self->GetNetworkVar<bool>(u"InUse")) {
		self->SetNetworkVar(u"startEffect", 5);

		self->AddTimer("ChangeBridge", 5);

		self->SetNetworkVar(u"InUse", true);
	}

	auto* player = user;

	GameMessages::TerminateInteraction(player->GetObjectID(), eTerminateType::FROM_INTERACTION, self->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void AmDrawBridge::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "ChangeBridge") {
		auto* bridge = GetBridge(self);

		if (bridge == nullptr) {
			return;
		}

		if (!self->GetVar<bool>(u"BridgeDown")) {
			self->SetVar(u"BridgeDown", true);

			MoveBridgeDown(self, bridge, true);
		} else {
			self->SetVar(u"BridgeDown", false);

			MoveBridgeDown(self, bridge, false);
		}

		self->SetNetworkVar(u"BridgeLeaving", true);
		self->SetNetworkVar(u"InUse", false);
	} else if (timerName == "SmashEffectBridge") {
		self->SetNetworkVar(u"SmashBridge", 5);
	} else if (timerName == "rotateBridgeDown") {
		auto* bridge = GetBridge(self);

		if (bridge == nullptr) {
			return;
		}

		self->SetNetworkVar(u"BridgeLeaving", false);

		auto* simplePhysicsComponent = bridge->GetComponent<SimplePhysicsComponent>();

		if (simplePhysicsComponent == nullptr) {
			return;
		}

		simplePhysicsComponent->SetAngularVelocity(NiPoint3Constant::ZERO);

		Game::entityManager->SerializeEntity(bridge);
	}
}

void AmDrawBridge::OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] const std::string& name = GeneralUtils::UTF16ToWTF8(event.msg.name);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	if (name == "BridgeBuilt") {
		self->SetVar(u"BridgeID", sender->GetObjectID());

		self->AddTimer("SmashEffectBridge", 45);

		self->SetNetworkVar(u"BridgeDead", true);

		sender->AddDieCallback([this, self, sender]() {
			NotifyDie(self, sender);
			});
	}
}

void AmDrawBridge::MoveBridgeDown(Entity* self, Entity* bridge, bool down) {
	auto* simplePhysicsComponent = bridge->GetComponent<SimplePhysicsComponent>();

	if (simplePhysicsComponent == nullptr) {
		return;
	}

	auto forwardVect = QuatUtils::Forward(simplePhysicsComponent->GetRotation());

	auto degrees = down ? 90.0f : -90.0f;

	const auto travelTime = 2.0f;

	forwardVect = forwardVect * static_cast<float>((degrees / travelTime) * (3.14f / 180.0f));

	simplePhysicsComponent->SetAngularVelocity(forwardVect);

	Game::entityManager->SerializeEntity(bridge);

	self->AddTimer("rotateBridgeDown", travelTime);
}

void AmDrawBridge::NotifyDie(Entity* self, Entity* other) {
	self->SetNetworkVar(u"InUse", false);
	self->SetVar(u"BridgeDown", false);

	self->CancelAllTimers();
}

Entity* AmDrawBridge::GetBridge(Entity* self) {
	const auto bridgeID = self->GetVar<LWOOBJID>(u"BridgeID");

	return Game::entityManager->GetEntity(bridgeID);
}

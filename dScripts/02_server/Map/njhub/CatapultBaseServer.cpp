#include "CatapultBaseServer.h"
#include "GeneralUtils.h"
#include "PetMessages.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "EntityManager.h"
#include "Entity.h"
#include "RenderComponent.h"

void CatapultBaseServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&CatapultBaseServer::OnNotifyObject>();
	registrar.Register<&CatapultBaseServer::OnTimerDone>();
}

void CatapultBaseServer::OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] const std::string& name = GeneralUtils::UTF16ToWTF8(event.msg.name);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	if (name == "BouncerBuilt") {
		// start a timer for the arm to player the with bouncer animation
		self->AddTimer("PlatAnim", .75);

		// set the bouncer so we can use it later
		self->SetVar(u"Bouncer", sender->GetObjectID());

		GameMessages::BouncerActiveStatus msg;
		msg.target = sender->GetObjectID();
		msg.bActive = true;
		msg.Send(UNASSIGNED_SYSTEM_ADDRESS);
	}
}

void CatapultBaseServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "PlatAnim") {
		// get the arm asset
		const auto arm = Game::entityManager->GetEntitiesInGroup(self->GetVarAsString(u"ArmGroup"));

		// tell the arm to the play the platform animation, which is just the arm laying there but with bouncer
		for (auto* obj : arm) {
			RenderComponent::PlayAnimation(obj, u"idle-platform");
			GameMessages::PlayNDAudioEmitter(obj->GetObjectID(), "{8cccf912-69e3-4041-a20b-63e4afafc993}").Send(UNASSIGNED_SYSTEM_ADDRESS);
			// set the art so we can use it again
			self->SetVar(u"Arm", obj->GetObjectID());
			break;
		}

		// start a timer till the bouncer actually bounces
		self->AddTimer("bounce", 3);
	} else if (timerName == "launchAnim") {
		// get the arm asset
		auto* arm = Game::entityManager->GetEntity(self->GetVar<LWOOBJID>(u"Arm"));
		if (arm == nullptr) return;

		// tell the arm to player the launcher animation
		auto animTime = 1;
		self->AddTimer("resetArm", animTime);
		RenderComponent::PlayAnimation(arm, u"launch");
	} else if (timerName == "bounce") {
		auto* bouncer = Game::entityManager->GetEntity(self->GetVar<LWOOBJID>(u"Bouncer"));
		if (bouncer == nullptr) return;

		// bounce all players
		bouncer->NotifyObject(bouncer, "bounceAllInProximity"); // Likely to trigger server side bounce, bodging this
		// add a delay to play the animation
		self->AddTimer("launchAnim", .3);
	} else if (timerName == "resetArm") {
		auto* arm = Game::entityManager->GetEntity(self->GetVar<LWOOBJID>(u"Arm"));
		if (arm == nullptr) return;

		// set the arm back to natural state
		RenderComponent::PlayAnimation(arm, u"idle");

		auto* bouncer = Game::entityManager->GetEntity(self->GetVar<LWOOBJID>(u"Bouncer"));
		if (bouncer == nullptr) return;

		// kill the bouncer
		GameMessages::NotifyClientObject(bouncer->GetObjectID(), u"TimeToDie").Send(UNASSIGNED_SYSTEM_ADDRESS);
		bouncer->Smash(self->GetObjectID(), eKillType::VIOLENT);
	}
}

#include "AgQbElevator.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "MovingPlatformComponent.h"

void AgQbElevator::OnStartup(Entity* self) {

}

//when the QB is finished being built by a player
void AgQbElevator::OnQuickBuildComplete(Entity* self, Entity* target) {
	self->SetProximityRadius(proxRadius, "elevatorProx");
	self->SetI64(u"qbPlayer", target->GetObjectID());

	float delayTime = killTime - endTime;
	if (delayTime < 1) delayTime = 1;

	// L_AG_QB_ELEVATOR: it waits for its builder
	if (auto* const platform = self->GetComponent<MovingPlatformComponent>()) platform->StopPathing();

	//add a timer that will kill the QB if no players get on in the killTime
	self->AddTimer("startKillTimer", killTime);
}

void AgQbElevator::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AgQbElevator::OnProximityUpdate>();
	registrar.Register<&AgQbElevator::OnTimerDone>();
}

void AgQbElevator::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	//make sure we haven't already started pathing.
	if (self->GetBoolean(u"qbPlayerRdy")) return;

	if (status == "ENTER") {
		Entity* builder = Game::entityManager->GetEntity(self->GetI64(u"qbPlayer"));
		if (builder && builder == entering) {
			//the builder has entered so cancel the start timer and just start moving
			self->SetBoolean(u"qbPlayerRdy", true);
			self->CancelTimer("StartElevator");

			if (auto* const platform = self->GetComponent<MovingPlatformComponent>()) platform->StartPathing();
		} else if (!self->GetBoolean(u"StartTimer")) {
			self->SetBoolean(u"StartTimer", true);
			self->AddTimer("StartElevator", startTime);
		}
	}
}

void AgQbElevator::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;

	if (timerName == "StartElevator") {
		if (auto* const platform = self->GetComponent<MovingPlatformComponent>()) platform->StartPathing();
	} else if (timerName == "startKillTimer") {
		killTimerStartup(self);
	} else if (timerName == "KillTimer") {
		self->Smash(self->GetObjectID(), eKillType::VIOLENT);
	}
}

void AgQbElevator::killTimerStartup(Entity* self) const {
	self->CancelAllTimers();
	self->AddTimer("KillTimer", endTime);
	self->SetNetworkVar<float>(u"startEffect", endTime); // Blinking effect
}

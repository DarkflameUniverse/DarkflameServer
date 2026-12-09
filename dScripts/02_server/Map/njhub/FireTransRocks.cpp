#include "FireTransRocks.h"
#include "ObjectMessages.h"

#include "Entity.h"
#include "EntityManager.h"
#include "MovingPlatformComponent.h"

void FireTransRocks::OnStartup(Entity* self) {
	if (!self->HasVar(u"RockManagerGroup")) self->SetVar<std::u16string>(u"RockManagerGroup", u"FireTransRocksManager");
}

void FireTransRocks::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FireTransRocks::OnArrivedAtDesiredWaypoint>();
	registrar.Register<&FireTransRocks::OnTimerDone>();
}

void FireTransRocks::OnArrivedAtDesiredWaypoint(Entity* self, GameMessages::ArrivedAtDesiredWaypoint& msg) {
	[[maybe_unused]] const uint32_t waypointIndex = msg.waypoint;
	if (waypointIndex == 1) {
		self->CancelTimer("PlatHold");
		self->AddTimer("PlatHold", 3.5f);
		return;
	}
	// The first manager there is hears that the rock is down
	const auto managers = Game::entityManager->GetEntitiesInGroup(self->GetVarAsString(u"RockManagerGroup"));
	if (!managers.empty()) {
		// Its script only (no client hears of it)
		GameMessages::NetGameMsgEvent<GameMessages::NotifyObject> notify;
		notify.msg.name = u"PlatformDown";
		notify.sender = self;
		managers.front()->HandleMsg(notify);
	}
}

void FireTransRocks::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName != "PlatHold") return;
	if (auto* const platform = self->GetComponent<MovingPlatformComponent>()) platform->GotoWaypoint(0);
}

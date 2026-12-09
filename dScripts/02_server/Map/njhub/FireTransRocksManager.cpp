#include "FireTransRocksManager.h"
#include "GeneralUtils.h"

#include <algorithm>

#include "Entity.h"
#include "EntityManager.h"
#include "MovingPlatformComponent.h"

void FireTransRocksManager::OnStartup(Entity* self) {
	self->CancelTimer("check");
	self->AddTimer("check", 5.0f);
	if (!self->HasVar(u"RockGroup")) self->SetVar<std::u16string>(u"RockGroup", u"FireTransRocks");
	if (!self->HasVar(u"NumberOfRocks")) self->SetVar<int32_t>(u"NumberOfRocks", 3);
}

void FireTransRocksManager::CheckForRocks(Entity* self) {
	const auto rocks = Game::entityManager->GetEntitiesInGroup(self->GetVarAsString(u"RockGroup"));
	// Not all there yet: look again in a second
	if (static_cast<int32_t>(rocks.size()) < self->GetVarAs<int32_t>(u"NumberOfRocks")) {
		self->CancelTimer("check");
		self->AddTimer("check", 1.0f);
		return;
	}
	self->CancelTimer("StartPlatforms");
	self->AddTimer("StartPlatforms", 5.0f);
}

void FireTransRocksManager::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FireTransRocksManager::OnNotifyObject>();
	registrar.Register<&FireTransRocksManager::OnTimerDone>();
}

void FireTransRocksManager::OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] const std::string& name = GeneralUtils::UTF16ToWTF8(event.msg.name);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	if (name != "PlatformDown" || !sender) return;
	auto down = self->GetVar<std::vector<LWOOBJID>>(u"PlatTable");
	if (std::ranges::find(down, sender->GetObjectID()) != down.end()) return;
	down.push_back(sender->GetObjectID());
	if (static_cast<int32_t>(down.size()) < self->GetVarAs<int32_t>(u"NumberOfRocks")) {
		self->SetVar<std::vector<LWOOBJID>>(u"PlatTable", down);
		return;
	}
	// All of them are down
	self->CancelTimer("restartPlatforms");
	self->AddTimer("restartPlatforms", 1.0f);
}

void FireTransRocksManager::SendRocksUp(Entity* self) {
	for (auto* const rock : Game::entityManager->GetEntitiesInGroup(self->GetVarAsString(u"RockGroup"))) {
		if (auto* const platform = rock->GetComponent<MovingPlatformComponent>()) platform->GotoWaypoint(1);
	}
}

void FireTransRocksManager::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "check") {
		CheckForRocks(self);
	} else if (timerName == "StartPlatforms") {
		SendRocksUp(self);
	} else if (timerName == "restartPlatforms") {
		self->SetVar<std::vector<LWOOBJID>>(u"PlatTable", {});
		SendRocksUp(self);
	}
}

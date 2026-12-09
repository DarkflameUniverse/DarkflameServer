#include "NtCombatChallengeServer.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ActivityMessages.h"
#include "ObjectMessages.h"
#include "EntityManager.h"
#include "EntityInfo.h"
#include "InventoryComponent.h"
#include "MissionComponent.h"

void NtCombatChallengeServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtCombatChallengeServer::OnUse>();
	registrar.Register<&NtCombatChallengeServer::OnDie>();
	registrar.Register<&NtCombatChallengeServer::OnHitOrHealResult>();
	registrar.Register<&NtCombatChallengeServer::OnFireEventServerSide>();
	registrar.Register<&NtCombatChallengeServer::OnMessageBoxResponse>();
	registrar.Register<&NtCombatChallengeServer::OnChildLoaded>();
	registrar.Register<&NtCombatChallengeServer::OnTimerDone>();
}

void NtCombatChallengeServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	GameMessages::NotifyClientObject(self->GetObjectID(), u"UI_Open", 0, 0, user->GetObjectID(), "").Send(user->GetSystemAddress());
}

void NtCombatChallengeServer::OnDie(Entity* self, GameMessages::DieEvent& event) {
	[[maybe_unused]] Entity* killer = event.sender;
	if (killer != self && killer != nullptr) {
		SpawnTargetDummy(self);
	}
}


void NtCombatChallengeServer::OnHitOrHealResult(Entity* self, GameMessages::HitOrHealResult& msg) {
	[[maybe_unused]] Entity* attacker = msg.attacker;
	[[maybe_unused]] int32_t damage = msg.damage;
	const auto playerID = self->GetVar<LWOOBJID>(u"playerID");

	auto* player = Game::entityManager->GetEntity(playerID);

	if (player == nullptr) {
		return;
	}

	auto totalDmg = self->GetVar<int32_t>(u"totalDmg");

	totalDmg += damage;

	self->SetVar(u"totalDmg", totalDmg);
	self->SetNetworkVar(u"totalDmg", totalDmg);

	GameMessages::PlayNDAudioEmitter(self->GetObjectID(), scoreSound).Send(UNASSIGNED_SYSTEM_ADDRESS);
}


void NtCombatChallengeServer::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	GameMessages::NotifyClientObject(self->GetObjectID(), u"UI_Close", 0, 0, sender->GetObjectID(), "").Send(sender->GetSystemAddress());
}


void NtCombatChallengeServer::OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	[[maybe_unused]] const std::u16string& userData = event.msg.userData;
	if (identifier == u"PlayButton" && button == 1 && !self->GetNetworkVar<bool>(u"bInUse")) {
		self->SetNetworkVar(u"bInUse", true);

		self->SetVar(u"playerID", sender->GetObjectID());

		auto* inventoryComponent = sender->GetComponent<InventoryComponent>();

		if (inventoryComponent != nullptr) {
			inventoryComponent->RemoveItem(3039, 1, eInventoryType::ALL);
		}

		GameMessages::PlayNDAudioEmitter(self->GetObjectID(), startSound).Send(UNASSIGNED_SYSTEM_ADDRESS);

		self->AddTimer("start_delay", 2.0f);

		GameMessages::ShowActivityCountdown countdown;
		countdown.target = self->GetObjectID();
		countdown.Send(sender->GetSystemAddress());

		self->SetNetworkVar(u"toggle", true);
	} else if (identifier == u"CloseButton") {
		GameMessages::NotifyClientObject(self->GetObjectID(), u"UI_Close", 1, 0, sender->GetObjectID(), "").Send(sender->GetSystemAddress());
	}
}

void NtCombatChallengeServer::SpawnTargetDummy(Entity* self) {
	const auto playerID = self->GetVar<LWOOBJID>(u"playerID");

	auto* player = Game::entityManager->GetEntity(playerID);

	if (player == nullptr) {
		return;
	}

	auto targetNumber = self->GetVar<int32_t>(u"TargetNumber");
	if (targetNumber == 0) targetNumber = 1;

	if (targetNumber > tTargets.size()) targetNumber = tTargets.size();

	self->SetVar<int32_t>(u"TargetNumber", targetNumber + 1);

	const auto dummyLOT = tTargets[targetNumber - 1];

	EntityInfo info{};
	info.lot = dummyLOT;
	info.spawnerID = self->GetObjectID();
	info.pos = self->GetPosition();
	info.rot = self->GetRotation();
	info.settings.Insert(u"custom_script_server", "scripts\\02_server\\Map\\NT\\L_NT_COMBAT_CHALLENGE_DUMMY.lua");

	auto* dummy = Game::entityManager->CreateEntity(info, nullptr, self);

	dummy->SetVar(u"challengeObjectID", self->GetObjectID());

	Game::entityManager->ConstructEntity(dummy);

	self->SetVar(u"currentDummy", dummy->GetObjectID());
}

void NtCombatChallengeServer::SetAttackImmunity(LWOOBJID objID, bool bTurnOn) {

}

void NtCombatChallengeServer::OnChildLoaded(Entity& self, GameMessages::ChildLoaded& msg) {
	[[maybe_unused]] GameMessages::ChildLoaded& childLoaded = msg;
	auto* const child = Game::entityManager->GetEntity(childLoaded.childID);

	if (child) {
		child->SetRotation(QuatUtils::FromEuler(QuatUtils::Euler(child->GetRotation()) += NiPoint3(0, PI, 0))); // rotate 180 degrees
	}

	self.SetVar(u"currentTargetID", child->GetObjectID());

	Game::entityManager->SerializeEntity(child);

	child->GetGroups().push_back("targets_" + std::to_string(self.GetObjectID()));
}

void NtCombatChallengeServer::ResetGame(Entity* self) {
	const auto totalDmg = self->GetVar<int32_t>(u"totalDmg");
	const auto playerID = self->GetVar<LWOOBJID>(u"playerID");

	auto* player = Game::entityManager->GetEntity(playerID);

	if (player != nullptr) {
		auto* missionComponent = player->GetComponent<MissionComponent>();

		if (missionComponent != nullptr) {
			for (const auto& mission : tMissions) {
				if (totalDmg >= mission.damage) {
					missionComponent->ForceProgressTaskType(mission.mission, 1, 1);
				}
			}
		}
	}

	self->SetVar(u"TargetNumber", 1);
	self->SetVar(u"playerID", LWOOBJID_EMPTY);
	self->SetVar(u"totalDmg", 0);
	self->SetNetworkVar(u"totalDmg", false);
	self->SetNetworkVar(u"update_time", 0);

	const auto& targetObjs = Game::entityManager->GetEntitiesInGroup("targets_" + std::to_string(self->GetObjectID()));

	for (auto* target : targetObjs) {
		target->Smash(self->GetObjectID());
	}

	const auto currentID = self->GetVar<LWOOBJID>(u"currentDummy");

	auto* current = Game::entityManager->GetEntity(currentID);

	if (current != nullptr) {
		current->Smash(self->GetObjectID());
	}
}

void NtCombatChallengeServer::OnActivityTimerUpdate(Entity* self, float timeRemaining) {
	self->SetNetworkVar(u"update_time", std::ceil(timeRemaining));

	if (timeRemaining <= 3) {
		GameMessages::PlayNDAudioEmitter(self->GetObjectID(), timerLowSound).Send(UNASSIGNED_SYSTEM_ADDRESS);
	} else {
		GameMessages::PlayNDAudioEmitter(self->GetObjectID(), timerSound).Send(UNASSIGNED_SYSTEM_ADDRESS);
	}
}

void NtCombatChallengeServer::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "start_delay") {
		self->SetVar(u"game_tick", gameTime);

		SpawnTargetDummy(self);

		self->AddTimer("game_tick", 1);

		self->SetNetworkVar(u"totalTime", gameTime);
	} else if (timerName == "game_tick") {
		auto gameTick = self->GetVar<float>(u"game_tick");

		gameTick -= 1;

		self->SetVar(u"game_tick", gameTick);

		if (gameTick <= 0) {
			ResetGame(self);

			GameMessages::PlayNDAudioEmitter(self->GetObjectID(), stopSound).Send(UNASSIGNED_SYSTEM_ADDRESS);

			self->AddTimer("reset_tick", 5);
		} else {
			self->AddTimer("game_tick", 1);

			OnActivityTimerUpdate(self, gameTick);
		}
	} else if (timerName == "reset_tick") {
		self->SetNetworkVar(u"toggle", false);
		self->SetNetworkVar(u"bInUse", false);
	}
}

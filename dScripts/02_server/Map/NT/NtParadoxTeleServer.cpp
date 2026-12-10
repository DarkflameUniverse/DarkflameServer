#include "NtParadoxTeleServer.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "CombatMessages.h"
#include "MovementMessages.h"
#include "EntityManager.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "RenderComponent.h"
#include "eStateChangeType.h"

namespace {
	// The players this tube is teleporting (its "teleportingPlayerTable" self variable, as the original script):
	// a player in it is not started again by this tube until the teleport ends
	constexpr auto TeleportingPlayersVar = u"teleportingPlayerTable";

	bool IsTeleporting(const Entity& self, const LWOOBJID playerID) {
		const auto& players = self.GetVar<std::vector<LWOOBJID>>(TeleportingPlayersVar);
		return std::ranges::find(players, playerID) != players.end();
	}

	void SetTeleporting(Entity& self, const LWOOBJID playerID, const bool teleporting) {
		auto players = self.GetVar<std::vector<LWOOBJID>>(TeleportingPlayersVar);
		const auto iter = std::ranges::find(players, playerID);
		if (teleporting && iter == players.end()) players.push_back(playerID);
		else if (!teleporting && iter != players.end()) players.erase(iter);
		self.SetVar<std::vector<LWOOBJID>>(TeleportingPlayersVar, players);
	}
}

void NtParadoxTeleServer::OnStartup(Entity* self) {
	self->SetProximityRadius(5, "teleport");
}

void NtParadoxTeleServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtParadoxTeleServer::OnPlayerLoaded>();
	registrar.Register<&NtParadoxTeleServer::OnProximityUpdate>();
}

void NtParadoxTeleServer::OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event) {
	[[maybe_unused]] Entity* player = event.sender;
	// A player back from a teleport that never ended (they left the world during it) can use the tube again
	if (player) SetTeleporting(*self, player->GetObjectID(), false);
}

void NtParadoxTeleServer::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (status != "ENTER" || !entering->IsPlayer() || name != "teleport") return;

	auto* player = entering;
	const auto playerID = player->GetObjectID();

	if (player->IsPlayer() && !IsTeleporting(*self, playerID)) {
		SetTeleporting(*self, playerID, true);

		GameMessages::SetStunned stun;
		stun.target = playerID;
		stun.StateChangeType = eStateChangeType::PUSH;
		stun.bCantAttack = true;
		stun.bCantEquip = true;
		stun.bCantInteract = true;
		stun.bCantJump = true;
		stun.bCantMove = true;
		stun.bCantTurn = true;
		stun.bCantUseItem = true;
		stun.Send(player->GetSystemAddress());

		auto animTime = RenderComponent::PlayAnimation(player, u"teledeath", 4.0f);
		if (animTime == 0.0f) animTime = 2.0f;

		self->AddCallbackTimer(animTime, [this, self, playerID]() {
			auto* player = Game::entityManager->GetEntity(playerID);

			if (player == nullptr) {
				return;
			}

			TeleportPlayer(self, player);
			});
	}

	auto* missionComponent = player->GetComponent<MissionComponent>();

	if (missionComponent != nullptr) {
		missionComponent->Progress(eMissionTaskType::SCRIPT, self->GetLOT());
	}
}

void NtParadoxTeleServer::TeleportPlayer(Entity* self, Entity* player) {
	auto destinationGroup = self->GetVar<std::u16string>(u"teleGroup");
	auto* destination = self;

	if (!destinationGroup.empty()) {
		const auto& groupObjs = Game::entityManager->GetEntitiesInGroup(GeneralUtils::UTF16ToWTF8(destinationGroup));

		if (!groupObjs.empty()) {
			destination = groupObjs[0];
		}
	}

	const auto destPosition = destination->GetPosition();
	const auto destRotation = destination->GetRotation();

	auto teleCinematic = self->GetVar<std::u16string>(u"Cinematic");

	if (!teleCinematic.empty()) {
		const auto teleCinematicUname = teleCinematic;
		GameMessages::PlayCinematic cinematic;
		cinematic.target = player->GetObjectID();
		cinematic.pathName = teleCinematicUname;
		cinematic.Send(player->GetSystemAddress());
	}

	GameMessages::Teleport(player->GetObjectID(), destPosition, destRotation, true).SendToClient(player->GetSystemAddress());

	RenderComponent::PlayAnimation(player, u"paradox-teleport-in", 4.0f);

	const auto animTime = 2;

	const auto playerID = player->GetObjectID();

	self->AddCallbackTimer(animTime, [this, self, playerID]() {
		auto* player = Game::entityManager->GetEntity(playerID);

		if (player == nullptr) {
			return;
		}

		UnlockPlayer(self, player);
		});

	const auto useSound = self->GetVar<std::string>(u"sound1");

	if (!useSound.empty()) {
		GameMessages::PlayNDAudioEmitter(player->GetObjectID(), useSound).Send(UNASSIGNED_SYSTEM_ADDRESS);
	}
}

void NtParadoxTeleServer::UnlockPlayer(Entity* self, Entity* player) {
	const auto playerID = player->GetObjectID();

	SetTeleporting(*self, playerID, false);

	GameMessages::SetStunned stun;
	stun.target = playerID;
	stun.StateChangeType = eStateChangeType::POP;
	stun.bCantAttack = true;
	stun.bCantEquip = true;
	stun.bCantInteract = true;
	stun.bCantJump = true;
	stun.bCantMove = true;
	stun.bCantTurn = true;
	stun.bCantUseItem = true;
	stun.Send(player->GetSystemAddress());

	auto teleCinematic = self->GetVar<std::u16string>(u"Cinematic");

	if (!teleCinematic.empty()) {
		const auto teleCinematicUname = teleCinematic;
		GameMessages::EndCinematic endCinematic;
		endCinematic.target = player->GetObjectID();
		endCinematic.pathName = teleCinematicUname;
		endCinematic.Send(player->GetSystemAddress());
	}
}

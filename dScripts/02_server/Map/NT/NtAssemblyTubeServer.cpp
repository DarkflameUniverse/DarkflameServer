#include "NtAssemblyTubeServer.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "CombatMessages.h"
#include "MovementMessages.h"
#include "EntityManager.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "eMissionState.h"
#include "RenderComponent.h"
#include "eEndBehavior.h"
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

void NtAssemblyTubeServer::OnStartup(Entity* self) {
	self->SetProximityRadius(5, "teleport");
}

void NtAssemblyTubeServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtAssemblyTubeServer::OnPlayerLoaded>();
	registrar.Register<&NtAssemblyTubeServer::OnProximityUpdate>();
}

void NtAssemblyTubeServer::OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event) {
	[[maybe_unused]] Entity* player = event.sender;
	// A player back from a teleport that never ended (they left the world during it) can use the tube again
	if (player) SetTeleporting(*self, player->GetObjectID(), false);
}

void NtAssemblyTubeServer::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (status != "ENTER" || !entering->IsPlayer() || name != "teleport") return;

	auto* player = entering;
	const auto playerID = player->GetObjectID();

	RunAssemblyTube(self, player);

	auto* missionComponent = player->GetComponent<MissionComponent>();

	if (missionComponent != nullptr) {
		missionComponent->Progress(eMissionTaskType::SCRIPT, self->GetLOT());
	}
}

void NtAssemblyTubeServer::RunAssemblyTube(Entity* self, Entity* player) {
	const auto playerID = player->GetObjectID();

	if (player->IsPlayer() && !IsTeleporting(*self, playerID)) {
		SetTeleporting(*self, playerID, true);

		auto teleCinematic = self->GetVar<std::u16string>(u"Cinematic");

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

		if (!teleCinematic.empty()) {
			const auto teleCinematicUname = teleCinematic;
			GameMessages::PlayCinematic cinematic;
			cinematic.target = player->GetObjectID();
			cinematic.pathName = teleCinematicUname;
			cinematic.allowGhostUpdates = true;
			cinematic.bCloseMultiInteract = true;
			cinematic.bSendServerNotify = true;
			cinematic.bUseControlledObjectForAudioListener = false;
			cinematic.endBehavior = eEndBehavior::RETURN;
			cinematic.hidePlayerDuringCine = false;
			cinematic.leadIn = -1;
			cinematic.leavePlayerLockedWhenFinished = false;
			cinematic.lockPlayer = true;
			cinematic.Send(player->GetSystemAddress());
		}

		RenderComponent::PlayAnimation(player, u"tube-sucker", 4.0f);

		const auto animTime = 3;

		self->AddCallbackTimer(animTime, [this, self, playerID]() {
			auto* player = Game::entityManager->GetEntity(playerID);

			if (player == nullptr) {
				return;
			}

			TeleportPlayer(self, player);
			});
	}
}

void NtAssemblyTubeServer::TeleportPlayer(Entity* self, Entity* player) {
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

	GameMessages::Teleport(player->GetObjectID(), destPosition, destRotation, true).SendToClient(player->GetSystemAddress());

	RenderComponent::PlayAnimation(player, u"tube-resurrect", 4.0f);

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

void NtAssemblyTubeServer::UnlockPlayer(Entity* self, Entity* player) {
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
}

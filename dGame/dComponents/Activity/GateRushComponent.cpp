#include "GateRushComponent.h"

#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "RacingMessages.h"
#include "MovementMessages.h"
#include "Logger.h"
#include "LeaderboardManager.h"
#include "dZoneManager.h"
#include "Zone.h"
#include "GeneralUtils.h"
#include "Spawner.h"
#include "HavokVehiclePhysicsComponent.h"

#include <algorithm>
#include <ranges>
#include <vector>
#include "SpawnerMessages.h"

GateRushComponent::GateRushComponent(Entity* parent, const int32_t componentID) : RacingControlComponent(parent, componentID) {
	RegisterMsg(&GateRushComponent::MsgConfigureGateRush);
	RegisterMsg(&GateRushComponent::MsgNotifyObject);
	RegisterMsg(&GateRushComponent::MsgGateRushVehicleHitGate);
}

void GateRushComponent::Serialize(RakNet::BitStream& outBitStream, const bool bIsInitialUpdate) {
	WriteRaceBase(outBitStream, bIsInitialUpdate);

	outBitStream.Write(bIsInitialUpdate);
	if (bIsInitialUpdate) {
		outBitStream.Write(m_GateCount);
		outBitStream.Write<uint16_t>(m_PathName.size());
		for (const auto character : m_PathName) outBitStream.Write(character);
	}
}

void GateRushComponent::RunRace(const float deltaTime) {
	const auto* const zone = Game::zoneManager->GetZone();
	const auto* const path = zone ? zone->GetPath(GeneralUtils::UTF16ToWTF8(m_PathName)) : nullptr;
	for (auto& player : m_RacingPlayers) {
		auto* const vehicle = Game::entityManager->GetEntity(player.vehicleID);
		auto* const playerEntity = Game::entityManager->GetEntity(player.playerID);
		if (!vehicle || !playerEntity) continue;
		if (SmashIfBelowMap(*playerEntity, *vehicle)) continue;

		// The racer's reset point is the last one of the path they passed (no laps)
		if (path) ScanResetPoints(player, *vehicle, *path);
	}
}

void GateRushComponent::MoveToLastReset(const RacingPlayerInfo& player, Entity& vehicle) {
	// The client's gate rush does nothing for the racing reset message, so the car is moved the way a car is placed
	// at the start: teleported (on its driver's client, and here) to the last reset point it passed, which is its
	// start marker before it passed any
	vehicle.SetPosition(player.respawnPosition);
	vehicle.SetRotation(player.respawnRotation);
	auto* const driver = Game::entityManager->GetEntity(player.playerID);
	if (driver) GameMessages::Teleport(vehicle.GetObjectID(), player.respawnPosition, player.respawnRotation, true).SendToClient(driver->GetSystemAddress());
}

void GateRushComponent::OnCountdownStart() {
	// The weapon pickups: no data ties their networks to the race, so they are found by what they spawn
	for (auto* const network : Game::zoneManager->GetSpawners() | std::views::values) {
		if (!network || network->GetIsActive()) continue;
		if (HavokVehiclePhysicsComponent::GetWeaponPowerupSkill(network->m_Info.templateID) == 0) continue;
		LOG("Gate rush: activating the weapon pickup network %s (LOT %i)", network->GetName().c_str(), network->m_Info.templateID);
		network->Activate();
	}

	const auto networkName = GeneralUtils::UTF16ToWTF8(m_PathName);
	const auto networks = Game::zoneManager->GetSpawnerIDsByName(networkName);
	if (networks.empty()) {
		LOG("Gate rush: no spawner network %s for the gates", networkName.c_str());
		return;
	}
	for (const auto network : networks) {
		GameMessages::SpawnerIsActive isActive;
		isActive.Send(network);
		if (isActive.bActive) continue;
		LOG("Gate rush: activating the gate network %s", networkName.c_str());
		GameMessages::SpawnerActivate().Send(network);
	}
}

void GateRushComponent::OnPlayerLoaded(Entity* player) {
	RacingControlComponent::OnPlayerLoaded(player);
	if (!player) return;
	for (const auto& [gateID, position] : m_Gates) {
		GameMessages::GateRushAddGate add;
		add.target = m_Parent->GetObjectID();
		add.objectID = gateID;
		add.pos = position;
		add.Send(player->GetSystemAddress());
	}
}

uint32_t GateRushComponent::GetGatesCollected(const LWOOBJID playerID) const {
	const auto it = m_Collected.find(playerID);
	return it == m_Collected.end() ? 0 : it->second.gates;
}

bool GateRushComponent::MsgConfigureGateRush(const GameMessages::ConfigureRacingControl& msg) {
	for (const auto& data : msg.racingSettings | std::views::values) {
		if (!data || data->GetKey() != u"Number_of_Gates" || data->GetValueType() != LDF_TYPE_S32) continue;
		m_GateCount = static_cast<uint16_t>(static_cast<const LDFData<int32_t>*>(data.get())->GetValue());
	}
	return true;
}

bool GateRushComponent::MsgNotifyObject(GameMessages::NetGameMsgEvent<GameMessages::NotifyObject>& event) {
	// Only a gate's script on this server tells the race of a gate
	if (event.IsFromClient() || !event.sender) return false;
	auto* const gate = event.sender;
	if (event.msg.name == u"AddGate") {
		m_Gates.insert_or_assign(gate->GetObjectID(), gate->GetPosition());
		const auto& position = gate->GetPosition();
		LOG_DEBUG("Gate rush: gate %llu added at (%.1f, %.1f, %.1f), %zu live", gate->GetObjectID(), position.x, position.y, position.z, m_Gates.size());
		GameMessages::GateRushAddGate add;
		add.target = m_Parent->GetObjectID();
		add.objectID = gate->GetObjectID();
		add.pos = gate->GetPosition();
		add.Send(UNASSIGNED_SYSTEM_ADDRESS);
		return true;
	}
	if (event.msg.name == u"RemoveGate") {
		m_Gates.erase(gate->GetObjectID());
		LOG_DEBUG("Gate rush: gate %llu removed, %zu live", gate->GetObjectID(), m_Gates.size());
		GameMessages::GateRushRemoveGate remove;
		remove.target = m_Parent->GetObjectID();
		remove.objectID = gate->GetObjectID();
		remove.Send(UNASSIGNED_SYSTEM_ADDRESS);
		return true;
	}
	return false;
}

bool GateRushComponent::MsgGateRushVehicleHitGate(GameMessages::NetGameMsgEvent<GameMessages::GateRushVehicleHitGate>& event) {
	if (!m_Started || m_Over) return false;

	const auto racer = std::ranges::find_if(m_RacingPlayers, [&event](const RacingPlayerInfo& player) {
		return !player.left && player.vehicleID == event.msg.vehicleID;
	});
	if (racer == m_RacingPlayers.end()) {
		LOG("Vehicle %llu that hit a gate is not a car of the race", event.msg.vehicleID);
		return false;
	}

	// A client tells of its own car
	auto* const vehicle = Game::entityManager->GetEntity(racer->vehicleID);
	if (!vehicle || !event.SenderControlsTarget(vehicle)) {
		LOG("Vehicle %llu that hit a gate is not driven by the player that sent it", event.msg.vehicleID);
		return false;
	}

	// A gate counts once, for the first car to hit it
	if (m_Gates.erase(event.msg.objHit) == 0) {
		LOG_DEBUG("Gate rush: vehicle %llu hit %llu, which is not a live gate", event.msg.vehicleID, event.msg.objHit);
		return false;
	}

	auto& collected = m_Collected[racer->playerID];
	collected.gates++;
	collected.last = std::chrono::steady_clock::now();
	LOG_DEBUG("Gate rush: player %llu collected gate %llu (%u of %u)", racer->playerID, event.msg.objHit, collected.gates, static_cast<uint32_t>(m_GateCount));

	GameMessages::GateRushPlayerCollectedGate gate;
	gate.target = m_Parent->GetObjectID();
	gate.playerID = racer->playerID;
	gate.Send(UNASSIGNED_SYSTEM_ADDRESS);

	if (collected.gates >= m_GateCount) EndRace();
	return true;
}

void GateRushComponent::EndRace() {
	m_Over = true;

	// Ranked by the gates collected (as the client's standings); a racer with as many gates as another is ahead when
	// they got there first
	std::vector<RacingPlayerInfo*> racers;
	for (auto& player : m_RacingPlayers) {
		if (!player.left) racers.push_back(&player);
	}
	std::ranges::stable_sort(racers, [this](const RacingPlayerInfo* first, const RacingPlayerInfo* second) {
		const auto a = m_Collected[first->playerID];
		const auto b = m_Collected[second->playerID];
		if (a.gates != b.gates) return a.gates > b.gates;
		return a.last < b.last;
	});

	const auto now = std::chrono::high_resolution_clock::now();
	const auto raceTime = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_StartTime);
	for (auto* const player : racers) {
		player->finished = ++m_Finished;
		player->raceTime = raceTime;
		auto* const playerEntity = Game::entityManager->GetEntity(player->playerID);
		if (!playerEntity) continue;

		// The race time, the gates collected (the client shows gates as laps) and whether they won, as a race's score
		LeaderboardManager::SaveScore(player->playerID, m_ActivityID, static_cast<float>(raceTime.count()) / 1000.0f, static_cast<float>(m_Collected[player->playerID].gates), static_cast<float>(player->finished == 1));
		SendPlayerFinished(m_Parent->GetObjectID(), *player, playerEntity->GetSystemAddress());
		ProgressFinishedRace(*player, *playerEntity);
	}
	m_FinishedPlayersPending = true;
	Game::entityManager->SerializeEntity(m_Parent);
}

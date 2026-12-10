#include "GateRushComponent.h"

#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"

#include <ranges>

GateRushComponent::GateRushComponent(Entity* parent, const int32_t componentID) : RacingControlComponent(parent, componentID) {
	RegisterMsg(&GateRushComponent::MsgConfigureGateRush);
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
	for (const auto& player : m_RacingPlayers) {
		auto* const vehicle = Game::entityManager->GetEntity(player.vehicleID);
		auto* const playerEntity = Game::entityManager->GetEntity(player.playerID);
		if (!vehicle || !playerEntity) continue;
		SmashIfBelowMap(*playerEntity, *vehicle);
	}
}

bool GateRushComponent::MsgConfigureGateRush(const GameMessages::ConfigureRacingControl& msg) {
	for (const auto& data : msg.racingSettings | std::views::values) {
		if (!data || data->GetKey() != u"Number_of_Gates" || data->GetValueType() != LDF_TYPE_S32) continue;
		m_GateCount = static_cast<uint16_t>(static_cast<const LDFData<int32_t>*>(data.get())->GetValue());
	}
	return true;
}

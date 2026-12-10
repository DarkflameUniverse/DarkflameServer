#ifndef GATERUSHCOMPONENT_H
#define GATERUSHCOMPONENT_H

#include "RacingControlComponent.h"
#include "eReplicaComponentType.h"

namespace GameMessages {
	struct ConfigureRacingControl;
}

/**
 * Gate rush control, as the client's LWOGateRushControlComponent: a race on the racing base where racers collect gates
 * instead of driving laps. It loads the racers and their cars and counts down as a racing control does.
 */
class GateRushComponent final : public RacingControlComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::GATE_RUSH_CONTROL;

	GateRushComponent(Entity* parent, const int32_t componentID);

	/**
	 * The racing base's blocks, then the gate rush's: a flag, the gates to collect (u16) and the race's path (u16
	 * length, then its characters). Written in the construction, as a racing control writes its laps and path.
	 */
	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	/**
	 * A running gate rush has no laps: only the death plane
	 */
	void RunRace(float deltaTime) override;

	// How many gates a racer collects to win (ConfigureRacingControl's Number_of_Gates; 0 until then, as the client)
	uint16_t GetGateCount() const { return m_GateCount; }

private:
	bool MsgConfigureGateRush(const GameMessages::ConfigureRacingControl& msg);

	uint16_t m_GateCount{ 0 };
};

#endif // GATERUSHCOMPONENT_H

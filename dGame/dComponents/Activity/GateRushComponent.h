#ifndef GATERUSHCOMPONENT_H
#define GATERUSHCOMPONENT_H

#include "RacingControlComponent.h"
#include "eReplicaComponentType.h"
#include "NiPoint3.h"

#include <map>

namespace GameMessages {
	struct ConfigureRacingControl;
	struct NotifyObject;
	struct GateRushVehicleHitGate;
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

	/**
	 * A smashed car comes back at the last reset point it passed (teleported: the client's gate rush ignores the reset message)
	 */
	void MoveToLastReset(const RacingPlayerInfo& player, Entity& vehicle) override;

	/**
	 * The gates come out as the countdown starts: the race's path is the zone's spawner network of the gates, which is
	 * not active on load (the map's gate network has activate on load off and nothing else activates it). The weapon
	 * pickups come out with them: the zone's inactive spawner networks of vehicle weapon pickups (the maps' "missiles"
	 * and "landmines", activate on load off too)
	 */
	void OnCountdownStart() override;

	/**
	 * A player loading in hears of the race's gates (the gates spawned before them)
	 */
	void OnPlayerLoaded(Entity* player) override;

	// How many gates a racer collects to win (ConfigureRacingControl's Number_of_Gates; 0 until then, as the client)
	uint16_t GetGateCount() const { return m_GateCount; }

	// The gates of the race that can be collected, with where they are
	const std::map<LWOOBJID, NiPoint3>& GetGates() const { return m_Gates; }

	// How many gates the racer collected
	uint32_t GetGatesCollected(LWOOBJID playerID) const;

private:
	bool MsgConfigureGateRush(const GameMessages::ConfigureRacingControl& msg);

	// A gate's script tells the race of it (AddGate when it spawns, RemoveGate when it dies): every client hears of it
	bool MsgNotifyObject(GameMessages::NetGameMsgEvent<GameMessages::NotifyObject>& event);

	// A racer's car hit a gate: a running race's live gate, hit by the car of the racer that sent it, is theirs
	bool MsgGateRushVehicleHitGate(GameMessages::NetGameMsgEvent<GameMessages::GateRushVehicleHitGate>& event);

	// A racer has the race's gates: the race ends for every racer, ranked by the gates they collected
	void EndRace();

	uint16_t m_GateCount{ 0 };

	std::map<LWOOBJID, NiPoint3> m_Gates;

	struct Collected {
		uint32_t gates{};
		// When the racer collected their last gate, for racers with as many gates as another
		std::chrono::steady_clock::time_point last{};
	};
	std::map<LWOOBJID, Collected> m_Collected;

	bool m_Over{ false };

	friend class GateRushTests;
	friend class GateRushLoadTests;
};

#endif // GATERUSHCOMPONENT_H

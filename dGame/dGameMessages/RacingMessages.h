#ifndef RACINGMESSAGES_H
#define RACINGMESSAGES_H

#include "eRacingPlayerEventType.h"
#include "GameMessages.h"
#include "NiPoint3.h"
#include "eRacingClientNotificationType.h"

#include <string>

// Game messages for racing, vehicles and modular assembly (car building).
// Field names follow the client (legouniverse.exe 1.10.64); fields are listed in wire order.
namespace GameMessages {
	// Server -> client.
	struct ModuleAssemblyDBDataForClient : public NetGameMsg {
		ModuleAssemblyDBDataForClient() : NetGameMsg(MessageType::Game::MODULE_ASSEMBLY_DB_DATA_FOR_CLIENT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID assemblyID{};
		std::u16string blob{};
	};

	// The five racing stats a car's parts add (its racing stats component's totals). Server only here.
	struct RacingStatModifiers {
		float topSpeed{};
		float acceleration{};
		float handling{};
		float stability{};
		float imagination{};
		bool operator==(const RacingStatModifiers&) const = default;
	};

	// Asks a car for its racing stat totals (filled in by its racing stats component)
	struct GetRacingStatModifiers : public GameMsg {
		GetRacingStatModifiers() : GameMsg(MessageType::Game::GET_RACING_STAT_MODIFIERS) {}

		RacingStatModifiers modifiers{}; // returned
	};

	// Replaces a car's racing stat totals; read when the vehicle is next built. Server only here (not sent).
	struct SetRacingStatModifiers : public GameMsg {
		SetRacingStatModifiers() : GameMsg(MessageType::Game::SET_RACING_STAT_MODIFIERS) {}

		RacingStatModifiers modifiers{};
	};

	// Client -> server. No payload.
	struct ModuleAssemblyQueryData : public NetGameMsg {
		ModuleAssemblyQueryData() : NetGameMsg(MessageType::Game::MODULE_ASSEMBLY_QUERY_DATA) {}
	};
	using ModuleAssemblyQueryDataEvent = NetGameMsgEvent<ModuleAssemblyQueryData>;

	// Client -> server.
	struct ModularAssemblyNIFCompleted : public NetGameMsg {
		ModularAssemblyNIFCompleted() : NetGameMsg(MessageType::Game::MODULAR_ASSEMBLY_NIF_COMPLETED) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID objectID{};
	};
	using ModularAssemblyNIFCompletedEvent = NetGameMsgEvent<ModularAssemblyNIFCompleted>;

	// Server -> client.
	struct NotifyVehicleOfRacingObject : public NetGameMsg {
		NotifyVehicleOfRacingObject() : NetGameMsg(MessageType::Game::NOTIFY_VEHICLE_OF_RACING_OBJECT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID racingObjectID{ LWOOBJID_EMPTY }; // optional
	};

	// Server -> client.
	struct RacingPlayerLoaded : public NetGameMsg {
		RacingPlayerLoaded() : NetGameMsg(MessageType::Game::RACING_PLAYER_LOADED) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID playerID{};
		LWOOBJID vehicleID{};
	};

	// Server -> client. Locks a vehicle's controls (the client brakes it when bLockWheels is set); the locked steering
	// and powerslide are what the vehicle keeps doing. A float of 0 is written as a single 0 bit.
	struct VehicleLockInput : public NetGameMsg {
		VehicleLockInput() : NetGameMsg(MessageType::Game::VEHICLE_LOCK_INPUT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bLockWheels{ true };
		bool bLockedPowerslide{};
		float fLockedX{};
		float fLockedY{};
	};

	// Server -> client.
	struct VehicleUnlockInput : public NetGameMsg {
		VehicleUnlockInput() : NetGameMsg(MessageType::Game::VEHICLE_UNLOCK_INPUT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bLockWheels{};
	};

	// Both directions. When received, the vehicle's physics component takes it and does nothing.
	struct VehicleSetWheelLockState : public NetGameMsg {
		VehicleSetWheelLockState() : NetGameMsg(MessageType::Game::VEHICLE_SET_WHEEL_LOCK_STATE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bExtraFriction{};
	using VehicleSetWheelLockStateEvent = NetGameMsgEvent<VehicleSetWheelLockState>;
		bool bLocked{};
	};

	// Server -> client.
	struct RacingSetPlayerResetInfo : public NetGameMsg {
		RacingSetPlayerResetInfo() : NetGameMsg(MessageType::Game::RACING_SET_PLAYER_RESET_INFO) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		int32_t currentLap{};
		uint32_t furthestResetPlane{};
		LWOOBJID playerID{};
		NiPoint3 respawnPos{};
		uint32_t upcomingPlane{};
	};

	// Server -> client.
	struct RacingResetPlayerToLastReset : public NetGameMsg {
		RacingResetPlayerToLastReset() : NetGameMsg(MessageType::Game::RACING_RESET_PLAYER_TO_LAST_RESET) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID playerID{};
	};

	// Server -> client.
	struct VehicleStopBoost : public NetGameMsg {
		VehicleStopBoost() : NetGameMsg(MessageType::Game::VEHICLE_STOP_BOOST) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bAffectPassive{};
	};

	// Server -> client.
	struct NotifyRacingClient : public NetGameMsg {
		NotifyRacingClient() : NetGameMsg(MessageType::Game::NOTIFY_RACING_CLIENT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		eRacingClientNotificationType eventType{ eRacingClientNotificationType::INVALID }; // optional
		int32_t param1{};
		LWOOBJID paramObj{};
		std::u16string paramStr{};
		LWOOBJID singleClient{};
	};

	// Server -> client. No payload.
	struct VehicleAddPassiveBoostAction : public NetGameMsg {
		VehicleAddPassiveBoostAction() : NetGameMsg(MessageType::Game::VEHICLE_ADD_PASSIVE_BOOST_ACTION) {}
	};

	// Server -> client. No payload.
	struct VehicleRemovePassiveBoostAction : public NetGameMsg {
		VehicleRemovePassiveBoostAction() : NetGameMsg(MessageType::Game::VEHICLE_REMOVE_PASSIVE_BOOST_ACTION) {}
	};

	// Server -> client. No payload.
	struct VehicleNotifyFinishedRace : public NetGameMsg {
		VehicleNotifyFinishedRace() : NetGameMsg(MessageType::Game::VEHICLE_NOTIFY_FINISHED_RACE) {}
	};

	// Client -> server. No payload. The vehicle's physics component takes it and does nothing.
	struct VehicleNotifyServerAddPassiveBoostAction : public NetGameMsg {
		VehicleNotifyServerAddPassiveBoostAction() : NetGameMsg(MessageType::Game::NOTIFY_SERVER_VEHICLE_ADD_PASSIVE_BOOST_ACTION) {}
	};
	using VehicleNotifyServerAddPassiveBoostActionEvent = NetGameMsgEvent<VehicleNotifyServerAddPassiveBoostAction>;

	// Client -> server. No payload. The vehicle's physics component takes it and does nothing.
	struct VehicleNotifyServerRemovePassiveBoostAction : public NetGameMsg {
		VehicleNotifyServerRemovePassiveBoostAction() : NetGameMsg(MessageType::Game::NOTIFY_SERVER_VEHICLE_REMOVE_PASSIVE_BOOST_ACTION) {}
	};
	using VehicleNotifyServerRemovePassiveBoostActionEvent = NetGameMsgEvent<VehicleNotifyServerRemovePassiveBoostAction>;

	// Client -> server.
	struct RacingClientReady : public NetGameMsg {
		RacingClientReady() : NetGameMsg(MessageType::Game::RACING_CLIENT_READY) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID playerID{};
	};
	using RacingClientReadyEvent = NetGameMsgEvent<RacingClientReady>;

	// Client -> server.
	struct RacingPlayerInfoResetFinished : public NetGameMsg {
		RacingPlayerInfoResetFinished() : NetGameMsg(MessageType::Game::RACING_PLAYER_INFO_RESET_FINISHED) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID playerID{};
	};
	using RacingPlayerInfoResetFinishedEvent = NetGameMsgEvent<RacingPlayerInfoResetFinished>;

	// Server only: something happened to a racer, told to their car (playerID; objectID: what it happened with)
	struct RacingPlayerEvent : public GameMsg {
		RacingPlayerEvent() : GameMsg(MessageType::Game::RACING_PLAYER_EVENT) {}
		eRacingPlayerEventType eventType{ eRacingPlayerEventType::INVALID };
		LWOOBJID playerID{ LWOOBJID_EMPTY };
		LWOOBJID objectID{ LWOOBJID_EMPTY };
	};

	// Client -> server. Sent when a vehicle drives through an imagination pickup.
	struct VehicleNotifyHitImaginationServer : public NetGameMsg {
		VehicleNotifyHitImaginationServer() : NetGameMsg(MessageType::Game::VEHICLE_NOTIFY_HIT_IMAGINATION_SERVER) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID pickupObjID{ LWOOBJID_EMPTY }; // optional
		LWOOBJID pickupSpawnerID{ LWOOBJID_EMPTY }; // optional
		int32_t pickupSpawnerIndex{ -1 }; // optional
		NiPoint3 vehiclePosition{ NiPoint3Constant::ZERO }; // optional
	};
	using VehicleNotifyHitImaginationServerEvent = NetGameMsgEvent<VehicleNotifyHitImaginationServer>;

	// Client -> server, to the vehicle: it drove through a weapon pickup (the pickup's client script tells the car, whose
	// vehicle physics adds its position and the pickup's spawner). Same fields and order as VehicleNotifyHitImaginationServer.
	struct VehicleNotifyHitWeaponPowerupServer : public NetGameMsg {
		VehicleNotifyHitWeaponPowerupServer() : NetGameMsg(MessageType::Game::VEHICLE_NOTIFY_HIT_WEAPON_POWERUP_SERVER) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID pickupObjID{ LWOOBJID_EMPTY }; // optional
		LWOOBJID pickupSpawnerID{ LWOOBJID_EMPTY }; // optional
		int32_t pickupSpawnerIndex{ -1 }; // optional
		NiPoint3 vehiclePosition{ NiPoint3Constant::ZERO }; // optional
	};
	using VehicleNotifyHitWeaponPowerupServerEvent = NetGameMsgEvent<VehicleNotifyHitWeaponPowerupServer>;

	// Server only: asked of a weapon pickup when a vehicle takes it; its script answers what the weapon gives
	// (how many casts, or for how long). iSkillID -1 keeps the pickup's own weapon skill.
	struct VehicleGetWeaponPowerupStats : public GameMsg {
		VehicleGetWeaponPowerupStats() : GameMsg(MessageType::Game::VEHICLE_GET_WEAPON_POWERUP_STATS) {}

		int32_t iSkillID{ -1 };
		int32_t iTimesCanCast{ 0 };
		float fTimeSecs{ -1.0f };
	};

	// Client -> server (the zone's gate rush): the racer's vehicle drove into a gate. The client reads objHit before
	// vehicleID.
	struct GateRushVehicleHitGate : public NetGameMsg {
		GateRushVehicleHitGate() : NetGameMsg(MessageType::Game::GATE_RUSH_VEHICLE_HIT_GATE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID vehicleID{ LWOOBJID_EMPTY }; // optional
		LWOOBJID objHit{ LWOOBJID_EMPTY }; // optional
	};
	using GateRushVehicleHitGateEvent = NetGameMsgEvent<GateRushVehicleHitGate>;

	// Server -> client: the racer collected a gate (every client counts it; the first racer to the race's count ends
	// the race).
	struct GateRushPlayerCollectedGate : public NetGameMsg {
		GateRushPlayerCollectedGate() : NetGameMsg(MessageType::Game::GATE_RUSH_PLAYER_COLLECTED_GATE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID playerID{};
	};

	// Server -> client: a gate of the race, where it is (the direction arrow points at the nearest one).
	struct GateRushAddGate : public NetGameMsg {
		GateRushAddGate() : NetGameMsg(MessageType::Game::GATE_RUSH_ADD_GATE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID objectID{ LWOOBJID_EMPTY }; // optional
		NiPoint3 pos{ NiPoint3Constant::ZERO }; // optional
	};

	// Server -> client: a gate of the race is gone.
	struct GateRushRemoveGate : public NetGameMsg {
		GateRushRemoveGate() : NetGameMsg(MessageType::Game::GATE_RUSH_REMOVE_GATE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID objectID{ LWOOBJID_EMPTY }; // optional
	};
};

#endif // RACINGMESSAGES_H

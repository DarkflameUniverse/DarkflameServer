/**
 * Thanks to Simon for his early research on the racing system.
 */

#pragma once

#include "BitStream.h"
#include "Entity.h"
#include "BaseRacingControlComponent.h"
#include "eReplicaComponentType.h"
#include <chrono>
#include <functional>

 /**
  * Information for each player in the race
  */
struct RacingPlayerInfo {

	/**
	 * The ID of the player
	 */
	LWOOBJID playerID;

	/**
	 * The ID of the car the player is driving
	 */
	LWOOBJID vehicleID;

	/**
	 * The index of this player in the list of players
	 */
	uint32_t playerIndex;

	/**
	 * Whether the player has finished loading or not
	 */
	bool playerLoaded;

	/**
	 * Scripted activity component score
	 */
	float data[10]{};

	/**
	 * Point that the player will respawn at if they smash their car
	 */
	NiPoint3 respawnPosition;

	/**
	 * Rotation that the player will respawn at if they smash their car
	 */
	NiQuaternion respawnRotation = QuatUtils::IDENTITY;

	/**
	 * The index in the respawn point the player is now at
	 */
	uint32_t respawnIndex;

	/**
	 * The number of laps the player has completed
	 */
	uint32_t lap;

	/**
	 * Whether or not the player has finished the race
	 */
	uint32_t finished;

	/**
	 * Unused
	 */
	uint16_t reachedPoints;

	/**
	 * The fastest lap time of the player
	 */
	std::chrono::milliseconds bestLapTime;

	/**
	 * The current lap time of the player
	 */
	std::chrono::high_resolution_clock::time_point lapTime;

	/**
	 * The number of times this player smashed their car
	 */
	uint32_t smashedTimes = 0;

	/**
	 * Whether or not this player has collected their rewards from completing the race
	 */
	bool collectedRewards = false;

	/**
	 * Unused
	 */
	std::chrono::milliseconds raceTime;

	/**
	 * The reset planes (path waypoints) the player is between, and how many planes they have driven back through
	 * since they last went forward through one, tracked the way the client tracks them
	 * (LWORacingControlComponent::HandlePlayerAddedToRace starts them at 0 and 1).
	 */
	uint32_t lastPlane = 0;
	uint32_t upcomingPlane = 1;
	uint32_t wrongWayCount = 0;

	/**
	 * Seconds left until a player going the wrong way is put back on the track, negative when not counting down
	 */
	float wrongWayTime = -1.0f;

	/**
	 * Whether the player left the race (exited or left the world): out of the activity's players, still in the post-race
	 * ranks and the results
	 */
	bool left = false;
};

/**
 * Component that's attached to a manager entity in each race zone that loads player vehicles, keep scores, etc.
 */
struct Path;
struct PathWaypoint;

namespace GameMessages {
	struct RacingClientReady;
	struct PlayerExit;
	struct ZoneLoadedInfo;
	struct RacingPlayerInfoResetFinished;
}

class RacingControlComponent : public BaseRacingControlComponent {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::RACING_CONTROL;

	RacingControlComponent(Entity* parentEntity, const int32_t componentID);

	void LoadConfigData() override;
	~RacingControlComponent();

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	/**
	 * Writes the activity's players and their values (the block after its flag)
	 */
	void WriteRacingPlayers(RakNet::BitStream& outBitStream) const;

	/**
	 * Writes what every race writes (the client's racing base): the activity's players, the players loading count,
	 * the loading players and the post-race ranks
	 */
	void WriteRaceBase(RakNet::BitStream& outBitStream, bool bIsInitialUpdate);
	void Run(float deltaTime) override;

	/**
	 * The race's own part of a running race (Run's, once it has started): the racers' laps along the race's path
	 */
	virtual void RunRace(float deltaTime);

	/**
	 * The countdown starts: every racer is on their start marker
	 */
	virtual void OnCountdownStart() {}

	/**
	 * Moves the racer's reset point along the path as their car drives it (the last reset point passed is where a
	 * smashed car comes back). onReached is told each path point the car reaches, in order; it returns true to stop.
	 */
	static void ScanResetPoints(RacingPlayerInfo& player, const Entity& vehicle, const Path& path, const std::function<bool(uint32_t)>& onReached = {});

	/**
	 * What a racer who finished counts for in the missions and statistics (not the lap times)
	 */
	void ProgressFinishedRace(const RacingPlayerInfo& player, Entity& playerEntity);

	/**
	 * A smashed car comes back: racing tells the clients to reset the player to their last reset point
	 */
	virtual void MoveToLastReset(const RacingPlayerInfo& player, Entity& vehicle);

	/**
	 * Smashes the racer's car when it is far below the map (a death plane); true when it did
	 */
	bool SmashIfBelowMap(Entity& playerEntity, Entity& vehicle);

	/**
	 * Invoked when a player loads into the zone.
	 */
	virtual void OnPlayerLoaded(Entity* player);

	/**
	 * Moves the player's reset planes as they drive through them and puts them back on the track when they have been
	 * going the wrong way for as long as the client counts down.
	 */
	void UpdateWrongWay(RacingPlayerInfo& player, const Entity& vehicle, const Path& path, float deltaTime);

	/**
	 * Moves the player's reset planes for the car being at position, like the client does each frame, and starts the
	 * wrong way countdown when they have driven back through a second plane.
	 */
	static void StepResetPlanes(RacingPlayerInfo& player, const std::vector<PathWaypoint>& waypoints, const NiPoint3& position);

	/**
	 * A racer finishing, as live: their vehicle's input is locked on their own client, without braking, then every
	 * client is told the race's leaderboard changed for them, four times in a row (a client showing the rewards shows it again).
	 */
	static void SendPlayerFinished(LWOOBJID raceID, const RacingPlayerInfo& player, const SystemAddress& driver);

	/**
	 * A racer leaving the race, as live: EXIT for them, then every client removes them from the race (param1: they
	 * have a final rank, i.e. they finished).
	 */
	static void SendPlayerExit(LWOOBJID raceID, const RacingPlayerInfo& player);

	/**
	 * A racer's car being ready, as live: every client is told the racer and their vehicle are loaded (live sent this
	 * at car load, before the racer's client said it was ready), then the vehicle is given its race. The wheels are
	 * not locked from here; live never sent the wheel lock state from the server.
	 */
	static void SendVehicleLoaded(LWOOBJID raceID, LWOOBJID playerID, LWOOBJID vehicleID);

	/**
	 * Every racer being ready, as live: every client is told the countdown starts (ACTIVITY_START). Nobody's car is
	 * reset here; live reset a car only after it was smashed.
	 */
	static void SendCountdownStart(LWOOBJID raceID);

	/**
	 * A racer is put back at their last reset point, as the server did when racing worked (at car load and at the
	 * countdown): every client hears the racer's reset info (SendResetInfo), then is told to reset the racer to it
	 * (SendResetToLastReset; at car load a second later)
	 */
	static void SendResetInfo(LWOOBJID raceID, const RacingPlayerInfo& player);
	static void SendResetToLastReset(LWOOBJID raceID, LWOOBJID playerID);

	/**
	 * The race starting, as live: ActivityStart to everyone, then each racer's vehicle unlocked on the racer's own
	 * client. drivers: each vehicle with its driver's address.
	 */
	static void SendRaceStart(LWOOBJID raceID, const std::vector<std::pair<LWOOBJID, SystemAddress>>& drivers);

	/**
	 * Initalize the player's vehicle.
	 *
	 * @param player The player who's vehicle to initialize.
	 * @param initialLoad Is this the first time the player is loading in this race?
	 */
	void LoadPlayerVehicle(Entity* player, uint32_t positionNumber, bool initialLoad = false);

	/**
	 * Invoked when the client says it has loaded in.
	 */
	void OnRacingClientReady(Entity* player);

	// A racer's client says its race is loaded / its car is back on the track. Only the racer that sent it: the
	// message names the player, who must be the player at the sender's address and a racer of this race.
	bool MsgRacingClientReady(GameMessages::NetGameMsgEvent<GameMessages::RacingClientReady>& event);
	bool MsgRacingPlayerInfoResetFinished(GameMessages::NetGameMsgEvent<GameMessages::RacingPlayerInfoResetFinished>& event);

	/**
	 * Invoked when the client says it should be smashed.
	 */
	void OnRequestDie(Entity* player, const std::u16string& deathType = u"");

	/**
	 * Invoked when the player has finished respawning.
	 */
	void OnRacingPlayerInfoResetFinished(Entity* player);

	/**
	 * Invoked when the player responds to the GUI.
	 */
	void HandleMessageBoxResponse(Entity* player, int32_t button, const std::string& id);

	// The player's answer to a message box of the race: for the player that answered, not for an answer to another
	// player's box.
	bool MsgMessageBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>& event);

	/**
	 * Get the racing data from a player's LWOOBJID.
	 */
	RacingPlayerInfo* GetPlayerData(LWOOBJID playerID);

	// The lap a racer (the player or their car) is on, counting from 1 (VehicleGetCurrentLap); 0 when not racing here
	uint32_t GetCurrentLap(LWOOBJID racerID) const;

	/**
	 * Where a racer goes when they leave the race: the race's own world; when this server does not have it (a test
	 * race such as the gate rush maps), the player's last world that was not an instance (where they joined the race
	 * from, the prototype hub) if the server has it; else Nimbus Station
	 */
	uint32_t ExitZone(const Entity& player) const;
	static uint32_t ExitZone(uint32_t mainWorld, uint32_t lastNonInstanceZone, bool lastAccessible);

	/**
	 * Whether a racer of this race drives the vehicle
	 */
	bool IsRacingVehicle(LWOOBJID vehicleID) const;

	/**
	 * The race of an object: its racing control, or its gate rush (the client's gate rush answers as a racing control
	 * to whatever asks for one)
	 */
	static RacingControlComponent* Of(const Entity* entity);

	/**
	 * Every race of the world (racing controls and gate rushes)
	 */
	static std::vector<RacingControlComponent*> All();

	bool MsgConfigureRacingControl(const GameMessages::ConfigureRacingControl& msg);

	// The zone is loaded: how many racers the race was started for (the match's players; 0 when none)
	bool MsgZoneLoadedInfo(GameMessages::ZoneLoadedInfo& msg);

	// A player left the world: a racer among them has left the race
	bool MsgPlayerExit(GameMessages::PlayerExit& msg);

	// The racer left the race: the next update's players block is without them, as live
	void OnRacerLeft(LWOOBJID playerID);

protected:
	friend class RacingReceivedTests; // the tests set racers up directly
	friend class GateRushTests;
	friend class GateRushLoadTests;

	/**
	 * The players that are currently racing
	 */
	std::vector<RacingPlayerInfo> m_RacingPlayers;

	/**
	 * The paths that are followed for the camera scenes
	 * Configurable in the ConfigureRacingControl msg with the key `Race_PathName`.
	 */
	std::u16string m_PathName;

	/**
	 * The ID of the activity for participating in this race
	 * Configurable in the ConfigureRacingControl msg with the key `activityID`.
	 */
	uint32_t m_ActivityID;

	/**
	 * The race's own world (the race's zone rounded down to 10: 1203 -> 1200), where racers return when they leave; 0
	 * when this server does not have it
	 */
	uint32_t m_MainWorld;

	/**
	 * The number of laps that are remaining for the winning player
	 */
	uint16_t m_RemainingLaps;

	/**
	 * The ID of the player that's currently winning the race
	 */
	LWOOBJID m_LeadingPlayer;

	/**
	 * The overall best lap from all the players
	 */
	float m_RaceBestLap;

	/**
	 * The overall best time from all the players
	 */
	float m_RaceBestTime;

	/**
	 * Whether or not the race has started
	 */
	bool m_Started;

	/**
	 * The time left until the race will start
	 */
	float m_StartTimer;

	/**
	 * The time left for loading the players
	 */
	float m_LoadTimer;

	/**
	 * Whether or not all players have loaded
	 */
	bool m_Loaded;

	/**
	 * The number of loaded players
	 */
	uint32_t m_LoadedPlayers;

	/**
	 * All the players that are in the lobby, loaded or not
	 */
	std::vector<LWOOBJID> m_LobbyPlayers;

	/**
	 * The number of players that have finished the race
	 */
	uint32_t m_Finished;

	/**
	 * The time the race was started
	 */
	std::chrono::high_resolution_clock::time_point m_StartTime;

	/**
	 * Timer for tracking how long a player was alone in this race
	 */
	float m_EmptyTimer;

	bool m_SoloRacing;

	/**
	 * Value for message box response to know if we are exiting the race via the activity dialogue
	 */
	const int32_t m_ActivityExitConfirm = 1;

	bool m_AllPlayersReady = false;

	/**
	 * Whether the activity's players (and their values) changed since the last update
	 */
	bool m_DirtyRacingPlayers = false;

	/**
	 * The players loading count the last update wrote
	 */
	uint32_t m_WrittenPlayerCount = 0;

	/**
	 * How many racers the race was started for (the match's players), 0 when it was not started for a match
	 */
	uint32_t m_ExpectedPlayers = 0;

	/**
	 * A racer finished: the update that carries the new rank and results goes first, the players block (their race
	 * values) in the update after it
	 */
	bool m_FinishedPlayersPending = false;

	/**
	 * @brief The number of laps in this race. Configurable in the ConfigureRacingControl msg
	 * with the key `Number_of_Laps`.
	 * 
	 */
	int32_t m_NumberOfLaps{ 3 };

	/**
	 * @brief The minimum number of players required to progress group achievements.
	 * Configurable with the ConfigureRacingControl msg with the key `Minimum_Players_for_Group_Achievements`.
	 * 
	 */
	int32_t m_MinimumPlayersForGroupAchievements{ 2 };
};

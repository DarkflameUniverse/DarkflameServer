#ifndef ACTIVITYMESSAGES_H
#define ACTIVITYMESSAGES_H

#include "GameMessages.h"
#include "NiQuaternion.h"
#include "eMatchUpdate.h"
#include "eMiniGameUpdate.h"

#include <array>

#include <string>

// Game messages for the activity lifecycle (minigames, races, shooting galleries, survival...).
// Field names and wire order match the client (legouniverse.exe 1.10.64). Fields are listed in wire order.
namespace GameMessages {
	// Server -> client. No payload.
	struct ActivityEnter : public NetGameMsg {
		ActivityEnter() : NetGameMsg(MessageType::Game::ACTIVITY_ENTER) {}
	};

	// Server -> client. No payload.
	struct ActivityExit : public NetGameMsg {
		ActivityExit() : NetGameMsg(MessageType::Game::ACTIVITY_EXIT) {}
	};

	// Server -> client. No payload.
	struct ActivityStart : public NetGameMsg {
		ActivityStart() : NetGameMsg(MessageType::Game::ACTIVITY_START) {}
	};

	// Server -> client.
	struct ActivityStop : public NetGameMsg {
		ActivityStop() : NetGameMsg(MessageType::Game::ACTIVITY_STOP) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bExit{};
		bool bUserCancel{};
	};

	// Server -> client.
	struct ActivityPause : public NetGameMsg {
		ActivityPause() : NetGameMsg(MessageType::Game::ACTIVITY_PAUSE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bPause{};
	};

	// Server -> client.
	struct StartActivityTime : public NetGameMsg {
		StartActivityTime() : NetGameMsg(MessageType::Game::START_ACTIVITY_TIME) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		float startTime{};
	};

	// Client -> server in the client, but historically also sent by DLU. Kept for completeness.
	struct RequestActivityEnter : public NetGameMsg {
		RequestActivityEnter() : NetGameMsg(MessageType::Game::REQUEST_ACTIVITY_ENTER) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bStart{};
		LWOOBJID userID{};
	};

	// Client -> server. Sent when the player leaves an activity (e.g. closes the minigame UI).
	struct RequestActivityExit : public NetGameMsg {
		RequestActivityExit() : NetGameMsg(MessageType::Game::REQUEST_ACTIVITY_EXIT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bUserCancel{};
		LWOOBJID userID{};
	};
	using RequestActivityExitEvent = NetGameMsgEvent<RequestActivityExit>;

	// Server -> client, to one client. bEnable opens the object's activity window for that player (a choice build's
	// choices: the player is stunned while it is open); false closes it.
	struct EnableActivity : public NetGameMsg {
		EnableActivity() : NetGameMsg(MessageType::Game::ENABLE_ACTIVITY) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bEnable{};
		bool bFail{};
	};

	// Client -> server. The player picked one of a choice build's selections: index counts from 0 in its selections;
	// user is the user the choice build last sent (0 when none had reached the client).
	struct ChoiceBuildSelectionConfirmed : public NetGameMsg {
		ChoiceBuildSelectionConfirmed() : NetGameMsg(MessageType::Game::CHOICE_BUILD_SELECTION_CONFIRMED) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		uint32_t index{};
		LWOOBJID user{};
	};
	using ChoiceBuildSelectionConfirmedEvent = NetGameMsgEvent<ChoiceBuildSelectionConfirmed>;

	// Server -> client.
	struct ShowActivityCountdown : public NetGameMsg {
		ShowActivityCountdown() : NetGameMsg(MessageType::Game::SHOW_ACTIVITY_COUNTDOWN) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bPlayAdditionalSound{};
		bool bPlayCountdownSound{};
		std::u16string sndName{};
		int32_t stateToPlaySoundOn{};
	};

	// Server -> client, to one client.
	struct MatchResponse : public NetGameMsg {
		MatchResponse() : NetGameMsg(MessageType::Game::MATCH_RESPONSE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		int32_t response{};
	};

	// Server -> client, to one client.
	struct MatchUpdate : public NetGameMsg {
		MatchUpdate() : NetGameMsg(MessageType::Game::MATCH_UPDATE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		// Name-value (LDF) text. Each byte is widened to one UTF-16 unit on the wire.
		std::string data{};
		eMatchUpdate type{};
	};

	// Client -> server. Join (type 0, value = activity ID) or ready/unready (type 1, value = ready) a match.
	struct MatchRequest : public NetGameMsg {
		MatchRequest() : NetGameMsg(MessageType::Game::MATCH_REQUEST) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID activator{};
		// Name-value (LDF) text, narrowed to one byte per character as DLU always did.
		std::string playerChoices{};
		int32_t type{};
		int32_t value{};
	};
	using MatchRequestEvent = NetGameMsgEvent<MatchRequest>;

	// Client -> server (and server -> client in the client's definition). Answered with the leaderboard.
	struct RequestActivitySummaryLeaderboardData : public NetGameMsg {
		RequestActivitySummaryLeaderboardData() : NetGameMsg(MessageType::Game::REQUEST_ACTIVITY_SUMMARY_LEADERBOARD_DATA) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		int32_t gameID{ 0 }; // optional
		int32_t queryType{ 1 }; // optional, a Leaderboard::InfoType
		int32_t resultsEnd{ 10 }; // optional
		int32_t resultsStart{ 0 }; // optional
		LWOOBJID targetID{}; // "target" in the client; renamed so it doesn't hide NetGameMsg::target
		bool weekly{};
		// Not on the wire: the player a server script asks for (its "user" key)
		LWOOBJID scriptUser{};
	};
	using RequestActivitySummaryLeaderboardDataEvent = NetGameMsgEvent<RequestActivitySummaryLeaderboardData>;

	// Server -> client, to one client (UNASSIGNED broadcasts). The payload is written by Leaderboard::Serialize.
	// When a client sends it, nothing is read (DLU only logs it).
	struct SendActivitySummaryLeaderboardData : public NetGameMsg {
		SendActivitySummaryLeaderboardData() : NetGameMsg(MessageType::Game::SEND_ACTIVITY_SUMMARY_LEADERBOARD_DATA) {}
		void Serialize(RakNet::BitStream& bitStream) const override;

		const Leaderboard* leaderboard{};
	};
	using SendActivitySummaryLeaderboardDataEvent = NetGameMsgEvent<SendActivitySummaryLeaderboardData>;

	// Server -> client, to one client (UNASSIGNED broadcasts).
	struct NotifyClientShootingGalleryScore : public NetGameMsg {
		NotifyClientShootingGalleryScore() : NetGameMsg(MessageType::Game::NOTIFY_CLIENT_SHOOTING_GALLERY_SCORE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		float addTime{};
		int32_t score{};
		LWOOBJID targetID{};
		NiPoint3 targetPos{};
	};

	// Client -> server. The player in the cannon's aim, which the cannon's shooting gallery component sends on.
	struct UpdateShootingGalleryRotation : public NetGameMsg {
		UpdateShootingGalleryRotation() : NetGameMsg(MessageType::Game::UPDATE_SHOOTING_GALLERY_ROTATION) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		float angle{};
		NiPoint3 facing{};
		NiPoint3 muzzlePos{};
	};
	using UpdateShootingGalleryRotationEvent = NetGameMsgEvent<UpdateShootingGalleryRotation>;

	// Server only: the cannon's settings, for its shooting gallery component. Velocity, cooldown (ms), minimum
	// distance, muzzle offset, time limit (-1 for none) and field of view go to the clients in its serialization; the
	// player offset (where the player is put) and the leaderboard flag stay on the server.
	struct SetShootingGalleryParams : public GameMsg {
		SetShootingGalleryParams() : GameMsg(MessageType::Game::SET_SHOOTING_GALLERY_PARAMS) {}
		NiPoint3 playerPosOffset{};
		float projectileVelocity{};
		float cooldown{};
		NiPoint3 muzzlePosOffset{};
		float minDistance{};
		float timeLimit = -1.0f;
		float cameraFOV{};
		bool bUseLeaderboards = true;
	};

	// Server only: the cannon's shot at a point. outVelVector is 0, 0, 0 when the point can't be reached;
	// bUseHighArc takes the steeper of the two arcs (the message's definition).
	struct CalculateFiringParameters : public GameMsg {
		CalculateFiringParameters() : GameMsg(MessageType::Game::CALCULATE_FIRING_PARAMETERS) {}
		NiPoint3 targetPos{};
		bool bUseHighArc{};
		NiPoint3 outSpawnPos{}; // returned
		NiPoint3 outVelVector{}; // returned
	};

	// Server -> every client, to a shooting gallery cannon: the reticule effects the client shows when a target is in
	// range and while the cannon cools down (the effect type names).
	struct SetShootingGalleryReticuleEffect : public NetGameMsg {
		SetShootingGalleryReticuleEffect() : NetGameMsg(MessageType::Game::SET_SHOOTING_GALLERY_RETICULE_EFFECT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		std::u16string cooldownType{};
		std::u16string inRangeType{};
	};

	// Client -> server.
	struct ShootingGalleryFire : public NetGameMsg {
		ShootingGalleryFire() : NetGameMsg(MessageType::Game::SHOOTING_GALLERY_FIRE) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		NiPoint3 targetPos{}; // the point shot at (not the object the message is for)
		NiQuaternion rotation = QuatUtils::IDENTITY; // written w, x, y, z
	};
	using ShootingGalleryFireEvent = NetGameMsgEvent<ShootingGalleryFire>;

	// Server -> every client, to a projectile launcher (a roller): the player now using it. The user's client takes
	// the launcher's input and hides most of its interface; every client keeps the user.
	struct UseLauncher : public NetGameMsg {
		UseLauncher() : NetGameMsg(MessageType::Game::USE_LAUNCHER) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID userID{ LWOOBJID_EMPTY }; // optional
	};

	// Server -> every client, to a projectile launcher: it may fire again (after StopLauncher); the user's client also
	// turns its camera to the launcher's. No payload.
	struct StartLauncher : public NetGameMsg {
		StartLauncher() : NetGameMsg(MessageType::Game::START_LAUNCHER) {}
	};

	// Server -> every client, to a projectile launcher: it stops firing and takes its aim off until StartLauncher
	struct StopLauncher : public NetGameMsg {
		StopLauncher() : NetGameMsg(MessageType::Game::STOP_LAUNCHER) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		bool bExit{};
		bool bUserCancel{};
	};

	// Server -> every client, to a projectile launcher: the skill its shots cast
	struct SetActiveProjectileSkill : public NetGameMsg {
		SetActiveProjectileSkill() : NetGameMsg(MessageType::Game::SET_ACTIVE_PROJECTILE_SKILL) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		int32_t skillID{};
	};

	// Client -> server, to a projectile launcher: its user's aim, every 0.2 seconds while it is on a target
	struct UpdateProjectileLauncherRotation : public NetGameMsg {
		UpdateProjectileLauncherRotation() : NetGameMsg(MessageType::Game::UPDATE_PROJECTILE_LAUNCHER_ROTATION) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		float angle{};
		NiPoint3 facing{};
		NiPoint3 muzzlePos{};
	};

	// Client -> server.
	struct ActivityStateChangeRequest : public NetGameMsg {
		ActivityStateChangeRequest() : NetGameMsg(MessageType::Game::ACTIVITY_STATE_CHANGE_REQUEST) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		LWOOBJID objectID{};
		int32_t value1{};
		int32_t value2{};
		std::u16string stringValue{};
	};
	using ActivityStateChangeRequestEvent = NetGameMsgEvent<ActivityStateChangeRequest>;
	// Server -> client, to the zone control object's minigame control component: one update to the minigame's teams
	// (eMiniGameUpdate). The client keeps the teams only from these; it never sends one.
	struct MiniGameUpdateClient : public NetGameMsg {
		MiniGameUpdateClient() : NetGameMsg(MessageType::Game::MINI_GAME_UPDATE_CLIENT) {}
		void Serialize(RakNet::BitStream& bitStream) const override;
		bool Deserialize(RakNet::BitStream& bitStream) override;

		// The update's data, as the client reads it
		static std::string TeamSkills(const std::array<int32_t, 5>& skills);
		static std::string TeamScore(uint32_t teamID, uint32_t scoreType, float score);
		static std::string PlayerScore(LWOOBJID playerID, uint32_t scoreType, float score);
		static std::string PlayerTeam(LWOOBJID playerID, uint32_t teamID);
		static std::string SwapTeams();
		static std::string RemovePlayer(LWOOBJID playerID);
		static std::string TeamColor(uint32_t teamID, int32_t color);
		static std::string Parameters(uint32_t numTeams, uint32_t playersPerTeam);
		static std::string TeamScores(uint32_t teamID, const std::array<float, 10>& scores);
		static std::string PlayerScores(LWOOBJID playerID, const std::array<float, 10>& scores);

		std::string data{}; // u32 byte count, then the bytes: a u32 eMiniGameUpdate, then its values, little endian
	};

	// Script requests to the object's activity component (not networked). An object without one leaves the defaults.

	// Adds the user (not 0) to the activity, unless it is full or already has them
	struct AddActivityUser : public GameMsg {
		AddActivityUser() : GameMsg(MessageType::Game::ADD_ACTIVITY_USER) {}
		LWOOBJID userID{};
	};

	// Removes the user; userID 0 removes everyone (bRemoveOnlyInactive: only users whose object is gone)
	struct RemoveActivityUser : public GameMsg {
		RemoveActivityUser() : GameMsg(MessageType::Game::REMOVE_ACTIVITY_USER) {}
		LWOOBJID userID{};
		bool bRemoveOnlyInactive{};
	};

	// Whether the user is in the activity and their object is loaded
	struct ActivityUserExists : public GameMsg {
		ActivityUserExists() : GameMsg(MessageType::Game::ACTIVITY_USER_EXISTS) {}
		LWOOBJID userID{};
		bool bExists{}; // returned
	};

	// The activity's user: its first user by object ID
	struct GetActivityUser : public GameMsg {
		GetActivityUser() : GameMsg(MessageType::Game::GET_ACTIVITY_USER) {}
		LWOOBJID userID{}; // returned
	};

	// Every user, ascending by object ID
	struct GetAllActivityUsers : public GameMsg {
		GetAllActivityUsers() : GameMsg(MessageType::Game::GET_ALL_ACTIVITY_USERS) {}
		std::vector<LWOOBJID> objects; // returned
	};

	// Server only: asked of the activator of a player's match join (MatchRequest with an activator: the object a car
	// was dropped on). Its script approves the player's choices (bOK; without it, or without an answer, the join is
	// refused), gives the player's worth (points) and the values kept for the destination map (finalValues, stored on
	// the player there as "matching.<key>").
	struct MatchGetDataForPlayer : public GameMsg {
		MatchGetDataForPlayer() : GameMsg(MessageType::Game::MATCH_GET_DATA_FOR_PLAYER) {}
		bool bOK{}; // returned
		int32_t points{ 1 }; // returned
		LWOOBJID player{};
		int32_t activityID{};
		LwoNameValue playerChoices{};
		LwoNameValue finalValues{}; // returned
	};

	// Server only: the player's activity reward, as text for the scripts: the coins, then the first two items with
	// their name, icon and count (0 and empty when there are fewer). It is the reward DistributeActivityRewards gives
	// (or gave) the player for the activity's rating.
	struct GetActivityReward : public GameMsg {
		GetActivityReward() : GameMsg(MessageType::Game::GET_ACTIVITY_REWARD) {}
		LWOOBJID playerID{};
		int32_t rewardMoney{}; // returned
		std::u16string rewardItem1Name{}; // returned
		std::u16string rewardItem1Image{}; // returned
		int32_t rewardItem1StackSize{}; // returned
		std::u16string rewardItem2Name{}; // returned
		std::u16string rewardItem2Image{}; // returned
		int32_t rewardItem2StackSize{}; // returned
	};

	// A request to start or stop the activity for a user. The original cannon scripts pass it on to their zone
	// control; nothing on the server acts on it itself.
	struct RequestActivityStartStop : public GameMsg {
		RequestActivityStartStop() : GameMsg(MessageType::Game::REQUEST_ACTIVITY_START_STOP) {}
		bool bStart{};
		LWOOBJID userID{};
	};

	// How many users the activity has
	struct GetNumActivityUsers : public GameMsg {
		GetNumActivityUsers() : GameMsg(MessageType::Game::GET_NUM_ACTIVITY_USERS) {}
		uint32_t numUsers{}; // returned
	};

	// One of the user's 10 values (typeIndex 0 to 9; others do nothing)
	struct SetActivityUserData : public GameMsg {
		SetActivityUserData() : GameMsg(MessageType::Game::SET_ACTIVITY_USER_DATA) {}
		LWOOBJID userID{};
		int32_t typeIndex{};
		float value{};
		LWOOBJID controlledID{};
	};

	// One of the user's 10 values; 0 for an unknown user or index
	struct GetActivityUserData : public GameMsg {
		GetActivityUserData() : GameMsg(MessageType::Game::GET_ACTIVITY_USER_DATA) {}
		LWOOBJID userID{};
		int32_t typeIndex{};
		float outValue{}; // returned
	};

	// The activity's ID: its "activityID" config, else its table's; -1 without an activity
	struct GetActivityID : public GameMsg {
		GetActivityID() : GameMsg(MessageType::Game::GET_ACTIVITY_ID) {}
		int32_t activityID{ -1 }; // returned
	};

	// Gives the user the activity's rewards (its loot for the activity's rating)
	struct DistributeActivityRewards : public GameMsg {
		DistributeActivityRewards() : GameMsg(MessageType::Game::DISTRIBUTE_ACTIVITY_REWARDS) {}
		LWOOBJID userID{};
		bool bAutoAddItems{};
		bool bAutoAddCurrency{};
		bool bUseTeam{};
	};

	// Starts a named activity timer, in game seconds: duration -1 never ends, updateInterval -1 sends no updates.
	// A name in use is logged and ignored.
	struct ActivityTimerSet : public GameMsg {
		ActivityTimerSet() : GameMsg(MessageType::Game::ACTIVITY_TIMER_SET) {}
		std::string name;
		float duration{ -1.0f };
		float updateInterval{ -1.0f };
	};

	// A timer's elapsed and remaining time (duration minus elapsed); an unknown name gives 0 and -1
	struct ActivityTimerGet : public GameMsg {
		ActivityTimerGet() : GameMsg(MessageType::Game::ACTIVITY_TIMER_GET) {}
		std::string name;
		float timeElapsed{}; // returned
		float timeRemaining{ -1.0f }; // returned
	};

	struct ActivityTimerStop : public GameMsg {
		ActivityTimerStop() : GameMsg(MessageType::Game::ACTIVITY_TIMER_STOP) {}
		std::string name;
	};

	struct ActivityTimerStopAllTimers : public GameMsg {
		ActivityTimerStopAllTimers() : GameMsg(MessageType::Game::ACTIVITY_TIMER_STOP_ALL_TIMERS) {}
	};

	// Restarts the timer from now
	struct ActivityTimerReset : public GameMsg {
		ActivityTimerReset() : GameMsg(MessageType::Game::ACTIVITY_TIMER_RESET) {}
		std::string name;
	};

	// Moves the timer's start timeToAdd seconds later (it has that much more to run)
	struct ActivityTimerModify : public GameMsg {
		ActivityTimerModify() : GameMsg(MessageType::Game::ACTIVITY_TIMER_MODIFY) {}
		std::string name;
		float timeToAdd{};
	};

	// To the activity object, every updateInterval; timeRemaining is -1 for a timer without a duration
	struct ActivityTimerUpdate : public GameMsg {
		ActivityTimerUpdate() : GameMsg(MessageType::Game::ACTIVITY_TIMER_UPDATE) {}
		std::string name;
		float timeElapsed{};
		float timeRemaining{ -1.0f };
	};

	// To the activity object, once the timer's elapsed time passes its duration; the timer is gone by then
	struct ActivityTimerDone : public GameMsg {
		ActivityTimerDone() : GameMsg(MessageType::Game::ACTIVITY_TIMER_DONE) {}
		std::string name;
		float timeElapsed{};
	};
};

#endif // ACTIVITYMESSAGES_H

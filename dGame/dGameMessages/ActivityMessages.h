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
};

#endif // ACTIVITYMESSAGES_H

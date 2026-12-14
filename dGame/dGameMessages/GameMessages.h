#ifndef GAMEMESSAGES_H
#define GAMEMESSAGES_H

#include "dCommonVars.h"
#include <map>
#include <type_traits>
#include <string>
#include <vector>
#include "eMovementPlatformState.h"
#include "NiPoint3.h"
#include "eEndBehavior.h"
#include "eCyclingMode.h"
#include "eLootSourceType.h"
#include "Brick.h"
#include "MessageType/Game.h"
#include "eGameMasterLevel.h"
#include "LDFFormat.h"

class AMFBaseValue;
class AMFArrayValue;
class Entity;
class Item;
class User;
class Leaderboard;
class LDFBaseData;

enum class eAnimationFlags : uint32_t;

enum class eUnequippableActiveType;
enum eInventoryType : uint32_t;
enum class eGameMasterLevel : uint8_t;
enum class eMatchUpdate : int32_t;
enum class eKillType : uint32_t;
enum class eObjectWorldState : uint32_t;
enum class eTerminateType : uint32_t;
enum class eControlScheme : uint32_t;
enum class eStateChangeType : uint32_t;
enum class ePetAbilityType : uint32_t;
enum class ePetTamingNotifyType : uint32_t;
enum class eUseItemResponse : uint32_t;
enum class eQuickBuildFailReason : uint32_t;
enum class eQuickBuildState : uint32_t;
enum class BehaviorSlot : int32_t;
enum class eVendorTransactionResult : uint32_t;
enum class eReponseMoveItemBetweenInventoryTypeCode : int32_t;
enum class eMissionState : int;
enum class AiState : uint32_t;

namespace GameMessages {
	/**
	 * A server-internal event, delivered only to the handlers entities/components/scripts registered with
	 * RegisterMsg. It never goes on the wire: it has no Serialize and no way to send it to a client.
	 */
	struct GameMsg {
		GameMsg(MessageType::Game gmId) : msgId{ gmId } {}
		virtual ~GameMsg() = default;

		// Delivers the message to the handlers registered on the target entity.
		bool Send();
		bool Send(const LWOOBJID _target);

		MessageType::Game msgId;
		LWOOBJID target{ LWOOBJID_EMPTY };
	};

	/**
	 * A game message that goes on the wire, to (Serialize) or from (Deserialize) a client; a received message is dispatched through the table in GameMessageHandler.cpp.
	 * It is not a GameMsg, so it cannot be delivered to local handlers by mistake. When local handlers need to
	 * observe a network message, wrap it in a NetGameMsgEvent.
	 */
	struct NetGameMsg {
		NetGameMsg(MessageType::Game gmId, eGameMasterLevel lvl) : msgId{ gmId }, requiredGmLevel{ lvl } {}
		NetGameMsg(MessageType::Game gmId) : NetGameMsg(gmId, eGameMasterLevel::CIVILIAN) {}
		virtual ~NetGameMsg() = default;

		// Sends the message to the specified client or
		// all clients if UNASSIGNED_SYSTEM_ADDRESS is specified
		void Send(const SystemAddress& sysAddr) const;

		// Sends the message to the specified client only and never broadcasts. Given UNASSIGNED_SYSTEM_ADDRESS
		// nothing is delivered (RakNet rejects a non-broadcast send without an address).
		void SendToClient(const SystemAddress& sysAddr) const;

		// Sends the message to every client except excluded (a RakNet broadcast with that address left out).
		// Used to echo a client's message to everyone else.
		void BroadcastExcept(const SystemAddress& excluded) const;

		// Writes the complete client packet (CLIENT/GAME_MSG header, target, msgId, then Serialize()) into bitStream.
		// This is exactly what Send(sysAddr) puts on the wire; tests use it to compare bytes without a server.
		void WritePacket(RakNet::BitStream& bitStream) const;

		// Reads what WritePacket writes before Serialize(): the CLIENT/GAME_MSG header, the target and the message ID.
		// Returns false if the stream is too short or holds a different kind of packet.
		static bool ReadPacketHeader(RakNet::BitStream& bitStream, LWOOBJID& target, MessageType::Game& msgId);

		virtual void Serialize(RakNet::BitStream& bitStream) const {}
		virtual bool Deserialize(RakNet::BitStream& bitStream) { return true; }

		MessageType::Game msgId;
		LWOOBJID target{ LWOOBJID_EMPTY };

		// Minimum GM level the sending client needs for the message to be dispatched.
		eGameMasterLevel requiredGmLevel;
	};

	// Whether player is an object's possessor, or the object itself
	bool SenderPlaysOrPossesses(const Entity* player, const Entity* target);

	/**
	 * A server-internal event carrying a network message, so entity/component handlers can react to a message
	 * received from (or about to be sent to) a client. Uses the network message's msgId for local dispatch.
	 */
	template<typename Msg>
	struct NetGameMsgEvent : public GameMsg {
		static_assert(std::is_base_of_v<NetGameMsg, Msg>, "NetGameMsgEvent carries a NetGameMsg");
		NetGameMsgEvent() : GameMsg(Msg{}.msgId) {}
		NetGameMsgEvent(const Msg& message) : GameMsg(message.msgId), msg{ message } { target = message.target; }
		// For a hot message the event takes over the message's contents (its behavior data is not copied)
		NetGameMsgEvent(Msg&& message) : GameMsg(message.msgId), msg{ std::move(message) } { target = msg.target; }

		// True when a client sent the message (a server-internal send leaves sender and sysAddr unset)
		bool IsFromClient() const { return sysAddr != UNASSIGNED_SYSTEM_ADDRESS; }

		// Whether the sender may act on target as itself: server-internal sends always may, a client's only when the
		// player it plays is the target (a message a client sends to another object is not acted on)
		bool SenderIsTarget(const Entity* const target) const { return !IsFromClient() || (sender && sender == target); }

		// Whether the sender may act for target: server-internal sends always may, a client's only when target is the
		// player it plays or the object that player possesses (their vehicle)
		bool SenderControlsTarget(const Entity* const target) const { return !IsFromClient() || SenderPlaysOrPossesses(sender, target); }

		Msg msg;

		// The client that sent it: its address, and the player it plays (nullptr when the address has none)
		SystemAddress sysAddr{ UNASSIGNED_SYSTEM_ADDRESS };
		Entity* sender{};
	};

	// Delivers a copy of a network message to the local handlers registered on msg.target (never to a client).
	// Returns whether a handler handled it. Handlers see (and may modify) only the copy.
	template<typename Msg>
	bool DeliverLocally(const Msg& msg) {
		NetGameMsgEvent<Msg> event(msg);
		return event.Send();
	}

	// Server-internal events (GameMsg). Wire messages live in the per-domain <Domain>Messages.h files.

	struct ZoneLoadedInfo : public GameMsg {
		ZoneLoadedInfo() : GameMsg(MessageType::Game::ZONE_LOADED_INFO) {}
		// How many players the instance was started for (the match's player count; 0 when not started for one)
		int32_t maxPlayersSoft{};
	};

	// A quickbuild is put in a state by the server (a script's SetRebuildState); the client hears of the state only
	// through the quickbuild's serialization
	struct SetRebuildState : public GameMsg {
		SetRebuildState() : GameMsg(MessageType::Game::SET_REBUILD_STATE) {}
		int32_t iState{};
	};

	// The zone control object hears that a player joined one of the world's local teams (iTeamID from 0)
	struct PlayerAddedToLocalTeam : public GameMsg {
		PlayerAddedToLocalTeam() : GameMsg(MessageType::Game::PLAYER_ADDED_TO_LOCAL_TEAM) {}
		LWOOBJID playerID{};
		int32_t iTeamID{};
	};

	// A projectile launcher's settings, from its script (server only). The client keeps the camera's field of view
	// (cameraFOV, 0: the camera's own), the cooldown in milliseconds, the projectile velocity and the minimum
	// distance; playerPosOffset is where its user sits.
	struct SetProjectileLauncherParams : public GameMsg {
		SetProjectileLauncherParams() : GameMsg(MessageType::Game::SET_PROJECTILE_LAUNCHER_PARAMS) {}
		NiPoint3 playerPosOffset{};
		float projectileVelocity{};
		float cooldown{};
		float minDistance{};
		float cameraFOV{};
	};

	// A projectile launcher asks its script which of its skill load out's levels its user gets (iLoadLevel, from 1);
	// a script that does not answer leaves the first
	struct GetActiveSkillLoadLevel : public GameMsg {
		GetActiveSkillLoadLevel() : GameMsg(MessageType::Game::GET_ACTIVE_SKILL_LOAD_LEVEL) {}
		int32_t iLoadLevel{ 1 };
	};

	struct ConfigureRacingControl : public GameMsg {
		ConfigureRacingControl() : GameMsg(MessageType::Game::CONFIGURE_RACING_CONTROL) {}
		LwoNameValue racingSettings{};
	};



	struct ActivityNotify : public GameMsg {
		ActivityNotify() : GameMsg(MessageType::Game::ACTIVITY_NOTIFY) {}

		LwoNameValue notification{};
	};


	// An emote was played at the object (or near it, with no target): its script hears of it (OnEmoteReceived)
	struct EmoteReceived : public GameMsg {
		EmoteReceived() : GameMsg(MessageType::Game::EMOTE_RECEIVED) {}

		// The object that played it
		LWOOBJID senderID{};
		int32_t emoteID{};
	};

	struct ChildLoaded : public GameMsg {
		ChildLoaded() : GameMsg(MessageType::Game::CHILD_LOADED) {}

		LOT templateID{};
		LWOOBJID childID{};
	};

	// Told to an object when a child leaves it (SetParentObj to another parent or to itself)
	struct ChildDetached : public GameMsg {
		ChildDetached() : GameMsg(MessageType::Game::CHILD_DETACHED) {}

		LWOOBJID childID{};
	};

	struct PlayerResurrectionFinished : public GameMsg {
		PlayerResurrectionFinished() : GameMsg(MessageType::Game::PLAYER_RESURRECTION_FINISHED) {}
	};


	struct GetObjectReportInfo : public GameMsg {
		AMFArrayValue* info{};
		AMFArrayValue* subCategory{};
		bool bVerbose{};
		LWOOBJID clientID{};

		GetObjectReportInfo() : GameMsg(MessageType::Game::GET_OBJECT_REPORT_INFO) {}
	};



	struct ResetModelToDefaults : public GameMsg {
		ResetModelToDefaults() : GameMsg(MessageType::Game::RESET_MODEL_TO_DEFAULTS) {}

		bool bResetPos{ true };
		bool bResetRot{ true };
		bool bUnSmash{ true };
		bool bResetBehaviors{ true };
	};


	struct GetPosition : public GameMsg {
		GetPosition() : GameMsg(MessageType::Game::GET_POSITION) {}

		NiPoint3 pos{};
	};

	struct SetFaction : public GameMsg {
		SetFaction() : GameMsg(MessageType::Game::SET_FACTION) {}

		int32_t factionID{};

		bool bIgnoreChecks{ false };
	};

	struct GetAngularVelocity : public GameMsg {
		GetAngularVelocity() : GameMsg(MessageType::Game::GET_ANGULAR_VELOCITY) {}

		NiPoint3 angVelocity{};
	};

	struct SetAngularVelocity : public GameMsg {
		SetAngularVelocity() : GameMsg(MessageType::Game::SET_ANGULAR_VELOCITY) {}

		NiPoint3 angVelocity{};

		bool bIgnoreDirtyFlags{};

		bool bForceFlagDirty{};
	};

	struct GetMissionState : public GameMsg {
		GetMissionState() : GameMsg(MessageType::Game::GET_MISSION_STATE) {}

		int32_t missionID{};
		eMissionState missionState{};
		bool cooldownInfoRequested{};
		bool cooldownFinished{};
	};

	struct GetFlag : public GameMsg {
		GetFlag() : GameMsg(MessageType::Game::GET_FLAG) {}

		uint32_t flagID{};
		bool flag{};
	};

	// The killer smashed an object (local, after the object's Die): the killer's character climbs its smashable chain
	struct SmashedObject : public GameMsg {
		SmashedObject() : GameMsg(MessageType::Game::SMASHED_OBJECT) {}

		LOT templateID{ LOT_NULL };
		LWOOBJID objectID{};
	};

	// Asks the killer's character for its smashable chain's loot (local); the handler returns false without an active
	// chain, else fills the active level's loot
	struct CheckSmashchainOverride : public GameMsg {
		CheckSmashchainOverride() : GameMsg(MessageType::Game::CHECK_SMASHCHAIN_OVERRIDE) {}

		int32_t lootMatrixID{};
		int32_t rarityTableIndex{};
		int32_t currencyIndex{};
		int32_t currencyLevel{};
	};

	struct GetFactionTokenType : public GameMsg {
		GetFactionTokenType() : GameMsg(MessageType::Game::GET_FACTION_TOKEN_TYPE) {}

		LOT tokenType{ LOT_NULL };
	};

	struct MissionNeedsLot : public GameMsg {
		MissionNeedsLot() : GameMsg(MessageType::Game::MISSION_NEEDS_LOT) {}

		LOT item{};
	};



	struct IsDead : public GameMsg {
		IsDead() : GameMsg(MessageType::Game::IS_DEAD) {}

		bool bDead{};
	};

	// Whether the object is in a faction (DestroyableComponent); server only
	struct BelongsToFaction : public GameMsg {
		BelongsToFaction() : GameMsg(MessageType::Game::BELONGS_TO_FACTION) {}

		int32_t factionID{};
		bool bIsInFaction{}; // returned
	};

	// The object's health (DestroyableComponent); server only
	struct SetHealth : public GameMsg {
		SetHealth() : GameMsg(MessageType::Game::SET_HEALTH) {}

		int32_t health{};
	};

	struct GetHealth : public GameMsg {
		GetHealth() : GameMsg(MessageType::Game::GET_HEALTH) {}

		int32_t health{}; // returned
	};

	struct SetMaxHealth : public GameMsg {
		SetMaxHealth() : GameMsg(MessageType::Game::SET_MAX_HEALTH) {}

		float health{};
	};

	struct GetMaxHealth : public GameMsg {
		GetMaxHealth() : GameMsg(MessageType::Game::GET_MAX_HEALTH) {}

		float health{}; // returned
	};

	// How long an animation of the object runs, in seconds (RenderComponent; 0 for one it doesn't have)
	struct GetAnimationTime : public GameMsg {
		GetAnimationTime() : GameMsg(MessageType::Game::GET_ANIMATION_TIME) {}

		std::u16string animationID{};
		float time{}; // returned
	};

	// Local only, as on the client: an object's destroyable sends one per stat (health, armor, imagination) on every
	// stat update while it isn't smashed; the equipped sets' stat triggers fire from it
	struct CheckTriggersAndFireIfNeeded : public GameMsg {
		CheckTriggersAndFireIfNeeded() : GameMsg(MessageType::Game::CHECK_TRIGGERS_AND_FIRE_IF_NEEDED) {}

		enum TriggerType : int32_t { Health = 1, Armor = 2, Imagination = 3 };

		int32_t triggerType{};
		int32_t param1{}; // the stat before the update
		int32_t param2{}; // the stat after it
		int32_t param3{}; // its maximum
	};

	// Local only, as on the client (which sends it to itself when its team breaks up): the player's copies of
	// teammates' team buffs count down
	struct RemoveTeamBuffs : public GameMsg {
		RemoveTeamBuffs() : GameMsg(MessageType::Game::REMOVE_TEAM_BUFFS) {}
	};


	struct GetGMInvis : public GameMsg {
		GetGMInvis() : GameMsg(MessageType::Game::GET_GM_INVIS) {}

		bool bGMInvis{ false };
  };

	struct ChildRemoved : public GameMsg {
		ChildRemoved() : GameMsg(MessageType::Game::CHILD_REMOVED) {}

		LWOOBJID childID{};
	};


	struct ObjectLoaded : public GameMsg {
		ObjectLoaded() : GameMsg(MessageType::Game::OBJECT_LOADED) {}

		LWOOBJID objectID{};
		LOT lot{};
	};

	struct NotifyCombatAIStateChange : public GameMsg {
		NotifyCombatAIStateChange() : GameMsg(MessageType::Game::NOTIFY_COMBAT_AI_STATE_CHANGE) {}

		AiState newState{};
		AiState prevState{};
	};
};
#endif // GAMEMESSAGES_H

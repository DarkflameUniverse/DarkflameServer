#ifndef SCRIPTMESSAGES_H
#define SCRIPTMESSAGES_H

#include "GameMessages.h"
#include "ActivityMessages.h"
#include "CombatMessages.h"
#include "EffectsMessages.h"
#include "MissionMessages.h"
#include "MovementMessages.h"
#include "ObjectMessages.h"
#include "PetMessages.h"
#include "PropertyMessages.h"
#include "QuickBuildMessages.h"
#include "ZoneMessages.h"

#include <string>

class Entity;

/**
 * Server-internal messages a script hears of that have no other DLU struct: each has the client's message ID and is
 * delivered with HandleMsg to the object whose script should hear it. The object a client message names by ID is
 * resolved once by the sender (an Entity*, never on the wire).
 *
 * The other script messages use the struct the components already use: the wire message wrapped in NetGameMsgEvent
 * (sender = the object that acted) or an existing GameMsg (EmoteReceived, ZoneLoadedInfo, ActivityNotify,
 * ChildLoaded, ChildRemoved). See the script conversion recipe for the full list.
 */
namespace GameMessages {
	// A script asks for the objects of a group (GetObjectsInGroup, a request: the answer is filled into objects). Any
	// object answers, from the world's objects; ignoreSpawners leaves out spawner objects. Objects in ID order.
	struct GetObjectsInGroup : public GameMsg {
		GetObjectsInGroup() : GameMsg(MessageType::Game::GET_OBJECTS_IN_GROUP) {}
		// case-sensitive
		std::string group;
		bool ignoreSpawners{ false };
		// leaves out the object asking
		bool ignoreSelf{ false };
		// in the order they joined the group
		std::vector<LWOOBJID> objects;
	};

	// A named timer of the object ran out
	struct TimerDone : public GameMsg {
		TimerDone() : GameMsg(MessageType::Game::TIMER_DONE) {}
		std::string name;
	};

	// An object entered or left one of the object's proximity radii
	struct ProximityUpdate : public GameMsg {
		ProximityUpdate() : GameMsg(MessageType::Game::PROXIMITY_UPDATE) {}
		Entity* other{};
		// The radius' name
		std::string name;
		// "ENTER" or "LEAVE"
		std::string status;
		// The monitoring object's own type (its Objects row), not the other object's, as the original engine gave it
		std::string objType;
		// Never filled in by the proximity monitor
		LWOOBJID ownerId{};
	};

	// Adds a named proximity sphere to the object (its ProximityMonitorComponent; made if it has none). A radius of
	// 0 or less is ignored. collisionGroup -1 is the default filter.
	struct SetProximityRadius : public GameMsg {
		SetProximityRadius() : GameMsg(MessageType::Game::SET_PROXIMITY_RADIUS) {}
		float radius{};
		std::string name;
		int32_t collisionGroup{ -1 };
	};

	// The objects inside a named proximity, by object ID; objType keeps only objects of that Objects type
	struct GetProximityObjects : public GameMsg {
		GetProximityObjects() : GameMsg(MessageType::Game::GET_PROXIMITY_OBJECTS) {}
		std::string name;
		std::string objType;
		std::vector<LWOOBJID> objects; // returned
	};

	// The object's name: a player's character name, the name the object was given (its "npcName", which SetName
	// replaces, or its "name" config), else the name of its LOT
	struct GetName : public GameMsg {
		GetName() : GameMsg(MessageType::Game::GET_NAME) {}
		std::u16string name; // returned
	};

	// Stops the object's pathing on the server (its MovementAIComponent); not networked, clients follow its movement
	struct StopPathing : public GameMsg {
		StopPathing() : GameMsg(MessageType::Game::STOP_PATHING) {}
	};

	// Turns the object toward faceTarget, or toward location when there is none, on the server; not networked,
	// clients see the rotation in the object's updates. degreesOff turns it that many more degrees about its up axis.
	struct FaceTarget : public GameMsg {
		FaceTarget() : GameMsg(MessageType::Game::FACE_TARGET) {}
		LWOOBJID faceTarget{};
		NiPoint3 location{};
		float degreesOff{};
		bool keepFacingTarget{};
		bool bInstant{};
	};

	// A script's mission progress for the target object. A player's MissionComponent acts on it (by taskType, see
	// MissionComponent::MsgUpdateMissionTask); other objects' scripts hear it as onUpdateMissionTask and may pass it on.
	struct UpdateMissionTask : public GameMsg {
		UpdateMissionTask() : GameMsg(MessageType::Game::UPDATE_MISSION_TASK) {}
		LWOOBJID taskTarget{}; // the "target" key: what the progress is about (the object killed, the activity, ...)
		float value{};
		int64_t value2{};
		std::u16string taskType;
		std::u16string wsValue;
		bool fromTeam{};
		bool bUpdateTeam{};
	};

	// A script's CastSkill: the object casts skillID (at optionalTargetID; optionalOriginatorID casts it as that
	// object). Handled by Lua::Messages::CastSkillFromLua, never delivered to handlers (CastSkill above is the
	// notification that a cast happened).
	struct CastSkillRequest : public GameMsg {
		CastSkillRequest() : GameMsg(MessageType::Game::CAST_SKILL) {}
		uint32_t skillID{};
		LWOOBJID optionalTargetID{};
		LWOOBJID optionalOriginatorID{};
		int32_t iCastType{};
	};

	// Pauses (bPaused) or resumes the object's path, or puts it on newPathName from waypoint newStartingPoint
	// (bUseNewPath). Not networked.
	struct FollowWaypoints : public GameMsg {
		FollowWaypoints() : GameMsg(MessageType::Game::FOLLOW_WAYPOINTS) {}
		bool bPaused{};
		bool bUseNewPath{};
		std::string newPathName;
		int32_t newStartingPoint{};
		bool bGoForward{ true };
	};

	// The point the object's AI is leashed to and how far it may go from it. Not networked.
	struct SetTetherPoint : public GameMsg {
		SetTetherPoint() : GameMsg(MessageType::Game::SET_TETHER_POINT) {}
		NiPoint3 tetherPt{};
		float radius{};
	};

	// A skill's SkillBehavior row; an unknown skill leaves everything 0 (cooldown in seconds)
	struct GetSkillInfo : public GameMsg {
		GetSkillInfo() : GameMsg(MessageType::Game::GET_SKILL_INFO) {}
		int32_t skillID{ -1 };
		std::string name; // returned (the server has no skill names: always empty)
		int32_t behaviorID{}; // returned
		int32_t imaginationCost{}; // returned
		int32_t cooldownGroup{}; // returned
		float cooldown{}; // returned
	};

	// The skill IDs the object has, ascending
	struct GetSkills : public GameMsg {
		GetSkills() : GameMsg(MessageType::Game::GET_SKILLS) {}
		std::vector<uint32_t> skills; // returned
	};

	// An object entered the object's phantom physics volume
	struct CollisionPhantom : public GameMsg {
		CollisionPhantom() : GameMsg(MessageType::Game::COLLISION_PHANTOM) {}
		Entity* other{};
	};

	// An object left the object's phantom physics volume
	struct OffCollisionPhantom : public GameMsg {
		OffCollisionPhantom() : GameMsg(MessageType::Game::OFF_COLLISION_PHANTOM) {}
		Entity* other{};
	};

	// The object was hit
	struct OnHit : public GameMsg {
		OnHit() : GameMsg(MessageType::Game::ON_HIT) {}
		Entity* attacker{};
	};

	// A hit or heal on the object was worked out
	struct HitOrHealResult : public GameMsg {
		HitOrHealResult() : GameMsg(MessageType::Game::HIT_OR_HEAL_RESULT) {}
		Entity* attacker{};
		int32_t damage{};
	};

	// A player in the zone died (sent to the zone control and the scripted activities)
	struct PlayerDied : public GameMsg {
		PlayerDied() : GameMsg(MessageType::Game::PLAYER_DIED) {}
		Entity* player{};
	};

	// A player left the zone (sent to the zone control and the scripted activities)
	struct PlayerExit : public GameMsg {
		PlayerExit() : GameMsg(MessageType::Game::PLAYER_EXIT) {}
		Entity* player{};
	};

	// A player started building the object's quick build
	struct RebuildStart : public GameMsg {
		RebuildStart() : GameMsg(MessageType::Game::REBUILD_START) {}
		Entity* user{};
	};

	// A builder placed, picked up, removed or (removed while holding) a model on the property (sent to the zone control)
	struct ZonePropertyModelPlaced : public GameMsg {
		ZonePropertyModelPlaced() : GameMsg(MessageType::Game::ZONE_PROPERTY_MODEL_PLACED) {}
		Entity* player{};
	};

	struct ZonePropertyModelPickedUp : public GameMsg {
		ZonePropertyModelPickedUp() : GameMsg(MessageType::Game::ZONE_PROPERTY_MODEL_PICKED_UP) {}
		Entity* player{};
	};

	struct ZonePropertyModelRemoved : public GameMsg {
		ZonePropertyModelRemoved() : GameMsg(MessageType::Game::ZONE_PROPERTY_MODEL_REMOVED) {}
		Entity* player{};
	};

	struct ZonePropertyModelRemovedWhileEquipped : public GameMsg {
		ZonePropertyModelRemovedWhileEquipped() : GameMsg(MessageType::Game::ZONE_PROPERTY_MODEL_REMOVED_WHILE_EQUIPPED) {}
		Entity* player{};
	};

	// A moving platform stopped at the waypoint it was sent to
	struct ArrivedAtDesiredWaypoint : public GameMsg {
		ArrivedAtDesiredWaypoint() : GameMsg(MessageType::Game::ARRIVED_AT_DESIRED_WAYPOINT) {}
		uint32_t waypoint{};
	};

	// A moving platform reached the first or last waypoint of its path
	struct PlatformAtLastWaypoint : public GameMsg {
		PlatformAtLastWaypoint() : GameMsg(MessageType::Game::PLATFORM_AT_LAST_WAYPOINT) {}
	};

	// A moving platform leaves a waypoint after waiting there
	struct Departed : public GameMsg {
		Departed() : GameMsg(MessageType::Game::DEPARTED) {}
		uint32_t waypoint{};
	};

	// A skill's event behavior fired on the object
	struct SkillEventFired : public GameMsg {
		SkillEventFired() : GameMsg(MessageType::Game::SKILL_EVENT_FIRED) {}
		Entity* caster{};
		// The behavior's effect handle
		std::string message;
	};

	// The object cast a skill
	struct CastSkill : public GameMsg {
		CastSkill() : GameMsg(MessageType::Game::CAST_SKILL) {}
		uint32_t skillID{};
	};

	// The script messages that are wire messages (NetGameMsgEvent: sender = the object that acted). A script
	// includes this header for all of them.
	using DieEvent = NetGameMsgEvent<Die>;
	using NotifyObjectEvent = NetGameMsgEvent<NotifyObject>;
	using RebuildNotifyStateEvent = NetGameMsgEvent<RebuildNotifyState>;
	using NotifyPetTamingMinigameEvent = NetGameMsgEvent<NotifyPetTamingMinigame>;
	using FireEventServerSideEvent = NetGameMsgEvent<FireEventServerSide>;
	using MissionDialogueOKEvent = NetGameMsgEvent<MissionDialogueOK>;
	using RespondToMissionEvent = NetGameMsgEvent<RespondToMission>;
	using PlayerLoadedEvent = NetGameMsgEvent<PlayerLoaded>;
	using MessageBoxRespondEvent = NetGameMsgEvent<MessageBoxRespond>;
	using ChoiceBoxRespondEvent = NetGameMsgEvent<ChoiceBoxRespond>;
	using ActivityStateChangeRequestEvent = NetGameMsgEvent<ActivityStateChangeRequest>;
	using CinematicUpdateEvent = NetGameMsgEvent<CinematicUpdate>;
	using RequestActivityExitEvent = NetGameMsgEvent<RequestActivityExit>;
	using ZonePropertyModelEquippedEvent = NetGameMsgEvent<ZonePropertyModelEquipped>;
	using ZonePropertyModelRotatedEvent = NetGameMsgEvent<ZonePropertyModelRotated>;
	using PlayerRailArrivedNotificationEvent = NetGameMsgEvent<PlayerRailArrivedNotification>;
	using ShootingGalleryFireEvent = NetGameMsgEvent<ShootingGalleryFire>;
}

#endif // SCRIPTMESSAGES_H

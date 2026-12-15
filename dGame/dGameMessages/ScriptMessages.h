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
#include <utility>
#include <vector>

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

	// Whether the object rides a rail
	struct GetIsOnRail : public GameMsg {
		GetIsOnRail() : GameMsg(MessageType::Game::GET_IS_ON_RAIL) {}
		bool bIsOnRail{}; // returned
	};

	// The loot matrix the object drops from
	struct GetCurrentLootMatrix : public GameMsg {
		GetCurrentLootMatrix() : GameMsg(MessageType::Game::GET_CURRENT_LOOT_MATRIX) {}
		int32_t iMatrix{}; // returned
	};

	// Removes the named proximity
	struct UnsetProximityRadius : public GameMsg {
		UnsetProximityRadius() : GameMsg(MessageType::Game::UNSET_PROXIMITY_RADIUS) {}
		std::string name;
	};

	// Removes every proximity
	struct ClearProximityRadius : public GameMsg {
		ClearProximityRadius() : GameMsg(MessageType::Game::CLEAR_PROXIMITY_RADIUS) {}
	};

	// Whether i64PlayerID is on the player's team and in this world
	struct TeamIsOnWorldMember : public GameMsg {
		TeamIsOnWorldMember() : GameMsg(MessageType::Game::TEAM_IS_ON_WORLD_MEMBER) {}
		LWOOBJID i64PlayerID{};
		bool bResult{}; // returned
	};

	// The player's game master level (0 and not a GM for anyone else)
	struct GetGMLevel : public GameMsg {
		GetGMLevel() : GameMsg(MessageType::Game::GET_GM_LEVEL) {}
		bool bIsGM{}; // returned
		uint8_t ucGMLevel{}; // returned
	};

	// Adds a faction to the object (bAddFaction false is not handled: no original server script sends it)
	struct ModifyFaction : public GameMsg {
		ModifyFaction() : GameMsg(MessageType::Game::MODIFY_FACTION) {}
		int32_t factionID{};
		bool bAddFaction{};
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

	// Server only: the player's teammates are told the player's UpdateMissionTask (per the message's definition).
	// Inferred from the client: every member but originalUpdatee gets it as an UpdateMissionTask with fromTeam set.
	struct TeamNotifyUpdateMissionTask : public GameMsg {
		TeamNotifyUpdateMissionTask() : GameMsg(MessageType::Game::TEAM_NOTIFY_UPDATE_MISSION_TASK) {}
		LWOOBJID originalUpdatee{};
		LWOOBJID taskTarget{}; // the "target" key
		float value{};
		int64_t value2{};
		std::u16string taskType;
		std::u16string wsValue;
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

	// Server only, from the combat AI to its own object: it is back in its base state (wander) after leashing home,
	// so a scripted AI resets too (the message's definition).
	struct ResetScriptedAIState : public GameMsg {
		ResetScriptedAIState() : GameMsg(MessageType::Game::RESET_SCRIPTED_AI_STATE) {}
	};

	// The object's movement went outside its tether (SetTetherPoint) while following or evading; the move was dropped
	struct LeftTetherRadius : public GameMsg {
		LeftTetherRadius() : GameMsg(MessageType::Game::LEFT_TETHER_RADIUS) {}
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

	// Script requests that only run on the server (none is networked); an object without the answering component
	// leaves the defaults

	// Every component of the object takes the rotation; clients see it in the object's updates
	struct SetRotation : public GameMsg {
		SetRotation() : GameMsg(MessageType::Game::SET_ROTATION) {}
		float x{};
		float y{};
		float z{};
		float w{ 1.0f };
		bool bIgnoreDirtyFlags{};
		bool bTeleport{};
	};

	// The movement AI's speed, absolute
	struct SetPathingSpeed : public GameMsg {
		SetPathingSpeed() : GameMsg(MessageType::Game::SET_PATHING_SPEED) {}
		float speed{};
	};

	// The object takes no damage while immune
	struct SetImmunity : public GameMsg {
		SetImmunity() : GameMsg(MessageType::Game::SET_IMMUNITY) {}
		bool immunity{};
		bool bDontGhost{};
	};

	// Whether targetID is the object's enemy (by faction, and only a destroyable target)
	struct IsEnemy : public GameMsg {
		IsEnemy() : GameMsg(MessageType::Game::IS_ENEMY) {}
		LWOOBJID targetID{};
		bool enemy{}; // returned
	};

	// Whether the object is a player
	struct IsCharacter : public GameMsg {
		IsCharacter() : GameMsg(MessageType::Game::IS_CHARACTER) {}
		bool isChar{}; // returned
	};

	// Gives the player the mission, as accepted
	struct AddMission : public GameMsg {
		AddMission() : GameMsg(MessageType::Game::ADD_MISSION) {}
		int32_t missionID{};
	};

	// Server only: the player completes the mission (accepting it first when they don't have it), with or without its
	// rewards
	struct CompleteMission : public GameMsg {
		CompleteMission() : GameMsg(MessageType::Game::COMPLETE_MISSION) {}
		int32_t missionID{};
		bool bShouldGiveRewards{ true };
	};

	// Server only: the activity's completion events for the user, or for every user in it when userID is empty
	struct CompleteActivity : public GameMsg {
		CompleteActivity() : GameMsg(MessageType::Game::COMPLETE_ACTIVITY) {}
		LWOOBJID userID{ LWOOBJID_EMPTY };
	};

	// The item in the inventory's slot (0-based); empty when none
	struct GetInventoryItemInSlot : public GameMsg {
		GetInventoryItemInSlot() : GameMsg(MessageType::Game::GET_INVENTORY_ITEM_IN_SLOT) {}
		int32_t slot{};
		int32_t inventoryType{};
		LWOOBJID itemID{}; // returned
	};

	// A script's event for the object's scripts (onFireEvent)
	struct FireEvent : public GameMsg {
		FireEvent() : GameMsg(MessageType::Game::FIRE_EVENT) {}
		LWOOBJID senderID{};
		std::u16string args;
	};

	// The movement AI goes on from the waypoint that holds it
	struct ContinueWaypoints : public GameMsg {
		ContinueWaypoints() : GameMsg(MessageType::Game::CONTINUE_WAYPOINTS) {}
	};

	// Sends the player to their last zone that was not an instance
	struct TransferToLastNonInstance : public GameMsg {
		TransferToLastNonInstance() : GameMsg(MessageType::Game::TRANSFER_TO_LAST_NON_INSTANCE) {}
		LWOOBJID playerID{};
		bool bUseLastPosition{ true };
	};

	// The object's Objects-table type ("Enemies", "NPC", ...)
	struct GetType : public GameMsg {
		GetType() : GameMsg(MessageType::Game::GET_TYPE) {}
		std::string objType; // returned
	};

	// How many of iObjTemplate the player has (every inventory)
	struct GetInvItemCount : public GameMsg {
		GetInvItemCount() : GameMsg(MessageType::Game::GET_INV_ITEM_COUNT) {}
		LOT iObjTemplate{ LOT_NULL };
		uint32_t itemCount{}; // returned
	};

	// The object's imagination
	struct SetImagination : public GameMsg {
		SetImagination() : GameMsg(MessageType::Game::SET_IMAGINATION) {}
		int32_t imagination{};
	};

	// Whether the player has the mission (in any state)
	struct GetHasMission : public GameMsg {
		GetHasMission() : GameMsg(MessageType::Game::GET_HAS_MISSION) {}
		int32_t iMissionID{};
		bool bHasMission{}; // returned
	};

	// Takes the activity's cost from user; bSucceeded when they could pay
	struct ChargeActivityCost : public GameMsg {
		ChargeActivityCost() : GameMsg(MessageType::Game::CHARGE_ACTIVITY_COST) {}
		LWOOBJID user{};
		bool bSucceeded{}; // returned
	};

	// A script's GoTo: the movement AI walks to target at speed (a fraction of its maximum) and stops within
	// stopDistance; Arrived{ pathType = "GoTo" } when it gets there, Cancelled when another order ends it first
	struct GoTo : public GameMsg {
		GoTo() : GameMsg(MessageType::Game::GO_TO) {}
		NiPoint3 targetPos{}; // the "target" key
		float speed{ 1.0f };
		float stopDistance{ 2.0f };
	};

	// A script's FollowTarget: the movement AI walks after targetID (see MovementAIComponent::FollowTarget)
	struct FollowTarget : public GameMsg {
		FollowTarget() : GameMsg(MessageType::Game::FOLLOW_TARGET) {}
		LWOOBJID targetID{};
		float radius{ 1.0f };
		float speed{ 1.0f };
		bool keepFollowing{};
		bool bRequireValidPath{};
		bool bValidPathFound{}; // returned
	};

	// To the object's scripts: a GoTo or FollowTarget a script gave got there, or the object reached a waypoint of a
	// level path. pathType names the mover ("GoTo", "FollowTarget", "Waypoint"); the path keys only with a level path.
	struct Arrived : public GameMsg {
		Arrived() : GameMsg(MessageType::Game::ARRIVED) {}
		std::string pathType;
		bool hasPath{};
		std::string pathName;
		int32_t wayPoint{}; // 0-based
		bool isLastPoint{};
		// The waypoint's config, name and value as the file has them, in order
		std::vector<std::pair<std::string, std::string>> actions;
	};

	// To the object's scripts: a GoTo or FollowTarget a script gave ended before it got there
	struct Cancelled : public GameMsg {
		Cancelled() : GameMsg(MessageType::Game::CANCELLED) {}
		std::string pathType;
	};

	// Which build the object runs in: bIsInternal only on an internal build, and the build's release pair
	struct GetVersioningInfo : public GameMsg {
		GetVersioningInfo() : GameMsg(MessageType::Game::GET_VERSIONING_INFO) {}
		bool bIsInternal{}; // returned
		int32_t iMajorRelease{}; // returned
		int32_t iVersionRelease{}; // returned
	};

	// The object's script component makes its state machine (once)
	struct UseStateMachine : public GameMsg {
		UseStateMachine() : GameMsg(MessageType::Game::USE_STATE_MACHINE) {}
	};

	// The script state machine (state.lua): a state's functions are the fields of the global table functionName
	struct AddState : public GameMsg {
		AddState() : GameMsg(MessageType::Game::ADD_STATE) {}
		std::string functionName;
		std::string stateName;
	};

	// A sub-state of the state added last
	struct AddSubState : public GameMsg {
		AddSubState() : GameMsg(MessageType::Game::ADD_SUB_STATE) {}
		std::string functionName;
		std::string subStateName;
	};

	// The messages the machine's states handle ("onA:onB:..."); it begins the machine
	struct AddMessage : public GameMsg {
		AddMessage() : GameMsg(MessageType::Game::ADD_MESSAGE) {}
		std::string messageName;
	};

	struct SetState : public GameMsg {
		SetState() : GameMsg(MessageType::Game::SET_STATE) {}
		std::string stateName;
	};

	struct SetSubState : public GameMsg {
		SetSubState() : GameMsg(MessageType::Game::SET_SUB_STATE) {}
		std::string subStateName;
	};

	// Bounces a player to niDestPt. Not sent to clients: the bounce is the client's own physics, so on the server
	// it only reaches the target's handlers (bounceSuccess stays false without one)
	struct BouncePlayer : public GameMsg {
		BouncePlayer() : GameMsg(MessageType::Game::BOUNCE_PLAYER) {}
		NiPoint3 niDestPt{};
		float fSpeed{};
		bool bUseHighArc{ true };
		LWOOBJID ObjIDBouncer{};
		bool disableMovement{};
		bool bEffectOnlyOnObject{};
		bool bStickLanding{};
		bool bounceSuccess{}; // returned
	};

	// Logs the machine's state changes from then on
	struct UseStateLogger : public GameMsg {
		UseStateLogger() : GameMsg(MessageType::Game::USE_STATE_LOGGER) {}
	};

	// The activity's player limit and active flag, each only when its modify flag is set; activityID when not -1
	struct SetActivityParams : public GameMsg {
		SetActivityParams() : GameMsg(MessageType::Game::SET_ACTIVITY_PARAMS) {}
		bool modifyMaxUsers{};
		int32_t maxUsers{};
		bool modifyActivityActive{};
		bool activityActive{};
		int32_t activityID{ -1 };
	};

	// The activity saves the user's activity values to its leaderboard
	struct UpdateActivityLeaderboard : public GameMsg {
		UpdateActivityLeaderboard() : GameMsg(MessageType::Game::UPDATE_ACTIVITY_LEADERBOARD) {}
		LWOOBJID userID{};
	};

	// The object's parent: the object that loaded it (objIDParent, empty for none)
	struct GetParentObj : public GameMsg {
		GetParentObj() : GameMsg(MessageType::Game::GET_PARENT_OBJ) {}
		LWOOBJID objIDParent{}; // returned
	};

	// Server only, to a quickbuild: show or hide its activator (the object players use to start building). Behaviour
	// inferred from the client: the activator object is made or removed, and the quickbuild's serialization says
	// whether it has one.
	struct DisplayRebuildActivator : public GameMsg {
		DisplayRebuildActivator() : GameMsg(MessageType::Game::DISPLAY_REBUILD_ACTIVATOR) {}
		bool bShow{};
	};

	// A quickbuild's state (eQuickBuildState)
	struct GetRebuildState : public GameMsg {
		GetRebuildState() : GameMsg(MessageType::Game::GET_REBUILD_STATE) {}
		int32_t iState{}; // returned
	};

	// The object possessing this one (a vehicle's driver, a mount's rider)
	struct GetPossessor : public GameMsg {
		GetPossessor() : GameMsg(MessageType::Game::GET_POSSESSOR) {}
		LWOOBJID possessorID{}; // returned
		int32_t possessionType{}; // returned, an ePossessionType
	};

	// The physics answers with the unit vector the object faces along
	struct GetForwardVector : public GameMsg {
		GetForwardVector() : GameMsg(MessageType::Game::GET_FORWARD_VECTOR) {}
		NiPoint3 niForwardVector{}; // returned
	};

	// The physics answers with its collision group
	struct GetCollisionGroup : public GameMsg {
		GetCollisionGroup() : GameMsg(MessageType::Game::GET_COLLISION_GROUP) {}
		int32_t colGroup{}; // returned
	};

	// Whether the object has a component of type iComponent
	struct HasComponentType : public GameMsg {
		HasComponentType() : GameMsg(MessageType::Game::HAS_COMPONENT_TYPE) {}
		int32_t iComponent{};
		bool bHasComponent{}; // returned
	};

	// How many are on the player's team, or only those in this world
	struct TeamGetSize : public GameMsg {
		TeamGetSize() : GameMsg(MessageType::Game::TEAM_GET_SIZE) {}
		bool bOnWorldOnly{};
		uint32_t size{}; // returned
	};

	// The physics answers from the object's rotation: unit vectors along each of its axes
	struct GetObjectDirectionVectors : public GameMsg {
		GetObjectDirectionVectors() : GameMsg(MessageType::Game::GET_OBJECT_DIRECTION_VECTORS) {}
		NiPoint3 up; // returned
		NiPoint3 down; // returned
		NiPoint3 left; // returned
		NiPoint3 right; // returned
		NiPoint3 forward; // returned
		NiPoint3 backward; // returned
	};

	struct SetArmor : public GameMsg {
		SetArmor() : GameMsg(MessageType::Game::SET_ARMOR) {}
		int32_t armor{};
	};

	struct GetMaxArmor : public GameMsg {
		GetMaxArmor() : GameMsg(MessageType::Game::GET_MAX_ARMOR) {}
		float armor{}; // returned
	};

	// Checks a precondition list on the object it is sent to: groups at any of ",;:" all have to pass, the
	// alternatives of a group at "|" one. The first group that fails names its first precondition.
	struct CheckListOfPreconditionsFromLua : public GameMsg {
		CheckListOfPreconditionsFromLua() : GameMsg(MessageType::Game::CHECK_LIST_OF_PRECONDITIONS_FROM_LUA) {}
		std::string PreconditionsToCheck;
		LWOOBJID requestingID{};
		int32_t Context{ -1 };
		bool bPass{ true }; // returned
		int32_t FailedPreconditionID{}; // returned
		std::string FailedReason; // returned
		int32_t IconID{}; // returned
		int32_t TargetAmount{}; // returned
		LOT TargetLOT{}; // returned
		LWOOBJID approvingID{}; // returned
		int32_t iPreconditionType{ -1 }; // returned; the list check leaves it at -1
	};

	// The same for one precondition
	struct CheckPrecondition : public GameMsg {
		CheckPrecondition() : GameMsg(MessageType::Game::CHECK_PRECONDITION) {}
		int32_t PreconditionID{};
		LWOOBJID requestingID{};
		int32_t Context{ -1 };
		bool bPass{ true }; // returned
		std::string FailedReason; // returned
		int32_t iPreconditionType{ -1 }; // returned
		int32_t IconID{}; // returned
		int32_t TargetAmount{}; // returned
		LOT TargetLOT{}; // returned
		LWOOBJID approvingID{}; // returned
	};

	// Puts items in the object's inventory (server only); bMailItemsIfInvFull mails what doesn't fit, else it is lost
	struct AddItemToInventory : public GameMsg {
		AddItemToInventory() : GameMsg(MessageType::Game::ADD_ITEM_TO_INVENTORY) {}
		LOT iObjTemplate{ LOT_NULL };
		int32_t itemCount{ 1 };
		int32_t invType{ -1 }; // the item's own inventory
		LWOOBJID iSubkey{};
		bool showFlyingLoot{ true };
		int32_t eLootTypeSource{}; // an eLootSourceType
		bool bBound{};
		bool bMailItemsIfInvFull{};
		bool wasAdded{}; // returned
		int32_t itemsTotal{}; // returned: how many of the LOT it holds now
		LWOOBJID newObjID{}; // returned: the item that holds the LOT now (AddNewItemToInventory)
	};

	// The object joins a group (at the end of its join order) unless it is in it already; the name is used whole
	struct AddObjectToGroup : public GameMsg {
		AddObjectToGroup() : GameMsg(MessageType::Game::ADD_OBJECT_TO_GROUP) {}
		std::string group;
	};

	// The object leaves a group; nothing when it isn't in it
	struct RemoveObjectFromGroup : public GameMsg {
		RemoveObjectFromGroup() : GameMsg(MessageType::Game::REMOVE_OBJECT_FROM_GROUP) {}
		std::string group;
	};

	// The objects inside the object's phantom volume, in ascending object ID order; none without a phantom
	struct GetObjectsInPhysicsBounds : public GameMsg {
		GetObjectsInPhysicsBounds() : GameMsg(MessageType::Game::GET_OBJECTS_IN_PHYSICS_BOUNDS) {}
		std::vector<LWOOBJID> objects; // returned
	};

	// An object's imagination now
	struct GetImagination : public GameMsg {
		GetImagination() : GameMsg(MessageType::Game::GET_IMAGINATION) {}
		int32_t imagination{}; // returned
	};

	struct GetMaxImagination : public GameMsg {
		GetMaxImagination() : GameMsg(MessageType::Game::GET_MAX_IMAGINATION) {}
		int32_t imagination{}; // returned: the maximum, truncated
	};

	// What an object is worth in an activity; its script answers
	struct GetActivityPoints : public GameMsg {
		GetActivityPoints() : GameMsg(MessageType::Game::GET_ACTIVITY_POINTS) {}
		float points{}; // returned
		float addTime{}; // returned: extra time the object awards
		float optionalModifier{};
	};

	// A moving platform travels to a waypoint of its path (and stops there unless bStopAtWaypoint is false)
	struct GoToWaypoint : public GameMsg {
		GoToWaypoint() : GameMsg(MessageType::Game::GO_TO_WAYPOINT) {}
		int32_t iPathIndex{};
		bool bAllowPathingDirectionChange{ true };
		bool bStopAtWaypoint{ true };
	};

	// How fast the object moves (its velocity's length)
	struct GetCurrentSpeed : public GameMsg {
		GetCurrentSpeed() : GameMsg(MessageType::Game::GET_CURRENT_SPEED) {}
		float fSpeed{}; // returned
	};

	// Turns the object's trigger on or off
	struct ToggleTrigger : public GameMsg {
		ToggleTrigger() : GameMsg(MessageType::Game::TOGGLE_TRIGGER) {}
		bool enable{};
	};

	// x, y and z as config text: the three numbers split by 0x1F, as rebuild_activators reads them
	struct CreatePositionString : public GameMsg {
		CreatePositionString() : GameMsg(MessageType::Game::CREATE_POSITION_STRING) {}
		float x{};
		float y{};
		float z{};
		std::u16string string; // returned
	};

	// How close a player must be to use the object
	struct GetInteractionDistance : public GameMsg {
		GetInteractionDistance() : GameMsg(MessageType::Game::GET_INTERACTION_DISTANCE) {}
		float fDistance{}; // returned
	};

	// The player that owns the item object; the object itself when nobody does
	struct GetItemOwner : public GameMsg {
		GetItemOwner() : GameMsg(MessageType::Game::GET_ITEM_OWNER) {}
		LWOOBJID ownerID{}; // returned
	};

	// The object's factions: faction is the first (0 without any)
	struct GetFaction : public GameMsg {
		GetFaction() : GameMsg(MessageType::Game::GET_FACTION) {}
		int32_t faction{}; // returned
		std::vector<int32_t> factionList; // returned; -1 is a faction too
	};

	// The object is moved (every client sees it unless bSetVarOnly)
	struct SetPosition : public GameMsg {
		SetPosition() : GameMsg(MessageType::Game::SET_POSITION) {}
		NiPoint3 pos{};
		bool bIgnoreDirtyFlags{};
		bool bSetVarOnly{};
		bool bTeleport{};
	};

	struct GetLinearVelocity : public GameMsg {
		GetLinearVelocity() : GameMsg(MessageType::Game::GET_LINEAR_VELOCITY) {}
		NiPoint3 linVelocity{}; // returned
		bool bFromHavokDirectly{};
	};

	struct GetArmor : public GameMsg {
		GetArmor() : GameMsg(MessageType::Game::GET_ARMOR) {}
		int32_t armor{}; // returned
	};

	// A player's coins
	struct GetCurrency : public GameMsg {
		GetCurrency() : GameMsg(MessageType::Game::GET_CURRENCY) {}
		int64_t currency{}; // returned
	};

	// The combat AI is switched on or off
	struct EnableCombatAIComponent : public GameMsg {
		EnableCombatAIComponent() : GameMsg(MessageType::Game::ENABLE_COMBAT_AI_COMPONENT) {}
		bool bEnable{};
	};

	// The combat AI adds ThreatToAdd to newThreatObjID's threat
	struct AddThreatRating : public GameMsg {
		AddThreatRating() : GameMsg(MessageType::Game::ADD_THREAT_RATING) {}
		LWOOBJID newThreatObjID{};
		int32_t ThreatToAdd{ 90 };
	};

	// The pet's taming preconditions (a precondition expression)
	struct SetPreconditions : public GameMsg {
		SetPreconditions() : GameMsg(MessageType::Game::SET_PRECONDITIONS) {}
		std::string Preconditions;
	};

	// The combat AI forgets every threat
	struct ClearThreatList : public GameMsg {
		ClearThreatList() : GameMsg(MessageType::Game::CLEAR_THREAT_LIST) {}
	};

	// Asked of the object a player is about to use: its script can refuse the use (bCanUse false), and nothing of the
	// use happens then
	struct CheckUseRequirements : public GameMsg {
		CheckUseRequirements() : GameMsg(MessageType::Game::CHECK_USE_REQUIREMENTS) {}
		bool bCanUse{ true }; // answered
		bool isFromUI{};
		LWOOBJID objIDUser{};
		LWOOBJID objIDObjectForUse{};
		LOT itemLOT{ LOT_NULL };
		bool bShowTooltip{ true };
		int32_t PreconditionContext{ -1 };
	};

	// Asked of the activity's object when it rewards a player: the rating the rewards are for (the activity's
	// script works it out; fValue1-5 are the player's first activity values)
	struct DoCalculateActivityRating : public GameMsg {
		DoCalculateActivityRating() : GameMsg(MessageType::Game::DO_CALCULATE_ACTIVITY_RATING) {}
		LWOOBJID userID{};
		float fValue1{};
		float fValue2{};
		float fValue3{};
		float fValue4{};
		float fValue5{};
		int32_t outActivityRating{}; // answered
	};

	// Told to a switch's object (its components, its script, then its notification requesters) when it turns on
	struct ObjectActivated : public GameMsg {
		ObjectActivated() : GameMsg(MessageType::Game::OBJECT_ACTIVATED) {}
		LWOOBJID activatorID{ LWOOBJID_EMPTY };
		LWOOBJID objectActivatedID{ LWOOBJID_EMPTY }; // the switch
		int32_t componentID{};
	};

	// ... and when it turns off: deactivatorID is the player who stepped off, else the switch itself (a timer reset)
	struct ObjectDeactivated : public GameMsg {
		ObjectDeactivated() : GameMsg(MessageType::Game::OBJECT_DEACTIVATED) {}
		LWOOBJID deactivatorID{ LWOOBJID_EMPTY };
		LWOOBJID objectActivatedID{ LWOOBJID_EMPTY };
	};

	// Told to the object by a physics component once its body exists (after the script's startup); phantoms say so
	struct PhysicsComponentReady : public GameMsg {
		PhysicsComponentReady() : GameMsg(MessageType::Game::PHYSICS_COMPONENT_READY) {}
		bool bPhantomPhysics{};
	};

	// Told to the activity's object when a user completes the activity (CompleteActivity), before its rating and
	// leaderboard: fValue1-5 are the user's first activity values
	struct DoCompleteActivityEvents : public GameMsg {
		DoCompleteActivityEvents() : GameMsg(MessageType::Game::DO_COMPLETE_ACTIVITY_EVENTS) {}
		LWOOBJID userID{};
		float fValue1{};
		float fValue2{};
		float fValue3{};
		float fValue4{};
		float fValue5{};
	};

	// Told to the activity's object once a completing user's leaderboard score is saved
	struct ActivityLeaderboardUpdated : public GameMsg {
		ActivityLeaderboardUpdated() : GameMsg(MessageType::Game::ACTIVITY_LEADERBOARD_UPDATED) {}
		LWOOBJID userID{};
	};

	// The size of one of the object's inventories
	struct GetInventorySize : public GameMsg {
		GetInventorySize() : GameMsg(MessageType::Game::GET_INVENTORY_SIZE) {}
		int32_t inventoryType{};
		uint32_t size{}; // returned
	};

	// The object's velocity is set (every client sees it)
	struct SetLinearVelocity : public GameMsg {
		SetLinearVelocity() : GameMsg(MessageType::Game::SET_LINEAR_VELOCITY) {}
		NiPoint3 linVelocity{};
		bool bIgnoreDirtyFlags{};
		bool bForceFlagDirty{};
		bool bCompareAgainstHavokVelocity{};
	};

	// The movement AI follows another level path from startPoint (the first when -1)
	struct SetCurrentPath : public GameMsg {
		SetCurrentPath() : GameMsg(MessageType::Game::SET_CURRENT_PATH) {}
		std::string pathName;
		int32_t startPoint{ -1 };
		bool bReverse{};
	};

	// What the object has equipped in an equip location ("hair", "special_r"...)
	struct GetEquippedItemInfo : public GameMsg {
		GetEquippedItemInfo() : GameMsg(MessageType::Game::GET_EQUIPPED_ITEM_INFO) {}
		std::string slot;
		LOT lotID{ LOT_NULL }; // returned
		LWOOBJID objectID{ LWOOBJID_EMPTY }; // returned
	};

	// Sent to a player: the pet that is out for them
	struct GetPetID : public GameMsg {
		GetPetID() : GameMsg(MessageType::Game::GET_PET_ID) {}
		LWOOBJID objID{}; // returned
	};

	// Sent to a pet: the object it is using its ability on
	struct GetPetAbilityObject : public GameMsg {
		GetPetAbilityObject() : GameMsg(MessageType::Game::GET_PET_ABILITY_OBJECT) {}
		LWOOBJID ObjIDAbilityObj{}; // returned
		bool bHasAbilityObj{}; // returned
	};

	// Sent to a pet: whether nobody owns it
	struct IsPetWild : public GameMsg {
		IsPetWild() : GameMsg(MessageType::Game::IS_PET_WILD) {}
		bool bIsPetWild{}; // returned
	};

	struct GetIsPet : public GameMsg {
		GetIsPet() : GameMsg(MessageType::Game::GET_IS_PET) {}
		bool bIsPet{}; // returned
		bool bIsWild{}; // returned: a pet nobody owns
		LWOOBJID OwnerID{}; // returned
	};

	// Sent to a pet: whether it is in a state (state N is bit N - 1 of its status)
	// Sets or clears one of the pet's state bits (iStateType 1 is the lowest bit)
	struct AddPetState : public GameMsg {
		AddPetState() : GameMsg(MessageType::Game::ADD_PET_STATE) {}
		int32_t iStateType{};
	};

	struct RemovePetState : public GameMsg {
		RemovePetState() : GameMsg(MessageType::Game::REMOVE_PET_STATE) {}
		int32_t iStateType{};
	};

	struct GetPetHasState : public GameMsg {
		GetPetHasState() : GameMsg(MessageType::Game::GET_PET_HAS_STATE) {}
		int32_t iStateType{};
		bool bHasState{}; // returned
	};

	// The movement AI stops where it is
	struct StopMoving : public GameMsg {
		StopMoving() : GameMsg(MessageType::Game::STOP_MOVING) {}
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

	// A choice build's pick was built (server only, to the choice build's scripts): its index in the selections and the
	// player who built it
	struct ChoicebuildComplete : public GameMsg {
		ChoicebuildComplete() : GameMsg(MessageType::Game::CHOICEBUILD_COMPLETE) {}
		uint32_t index{};
		LWOOBJID user{};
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

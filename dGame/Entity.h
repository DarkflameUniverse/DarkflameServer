#pragma once

#include <chrono>
#include <map>
#include <functional>
#include <tuple>
#include <typeinfo>
#include <type_traits>
#include <unordered_map>
#include <algorithm>
#include <vector>

#include "NiPoint3.h"
#include "NiQuaternion.h"
#include "LDFFormat.h"
#include "eKillType.h"
#include "Observable.h"
#include "Profiler.h"
#include "ObjectLoadState.h"
#include "MsgOrder.h"

namespace GameMessages {
	struct GameMsg;
	template<typename Msg> struct NetGameMsgEvent;
	struct Use;
	struct ActivityNotify;
	struct ShootingGalleryFire;
	struct MessageBoxRespond;
	struct FireEventServerSide;
	struct ChildLoaded;
	struct PlayerResurrectionFinished;
	struct RequestServerObjectInfo;
	struct ReportOffensiveModel;
	struct ReportOffensiveProperty;
	struct ModularBuildMoveAndEquip;
	struct ModularBuildConvertModel;
	struct UnUseBBBModel;
	struct RequestUse;
	struct ChildRemoved;
	struct GetSpawnedObjectSpawnerInfo;
	struct GetObjectsInGroup;
	struct SetProximityRadius;
	struct GetName;
	struct SetRotation;
	struct IsCharacter;
	struct GetType;
	struct GetVersioningInfo;
	struct GetParentObj;
	struct CheckListOfPreconditionsFromLua;
	struct CheckPrecondition;
	struct AddObjectToGroup;
	struct GetItemOwner;
	struct GetInteractionDistance;
	struct HasComponentType;
	struct CreatePositionString;
	struct GetCurrentSpeed;
	struct GetGMLevel;
	struct GetLinearVelocity;
	struct RemoveObjectFromGroup;
	struct FaceTarget;
	struct ZoneLoadedInfo;
};

namespace MessageType {
	enum class Game : uint16_t;
}

namespace Loot {
	class Info;
};

namespace tinyxml2 {
	class XMLDocument;
};

class Player;
class User;
class Spawner;
class ScriptComponent;
class dpEntity;
class EntityTimer;
class Component;
class Item;
class Character;
class EntityCallbackTimer;
class PositionUpdate;
struct EntityInfo;
enum class eTriggerEventType;
enum class eGameMasterLevel : uint8_t;
enum class eReplicaComponentType : uint32_t;
enum class eReplicaPacketType : uint8_t;
enum class eCinematicEvent : uint32_t;

namespace CppScripts {
	class Script;
};

/**
 * An entity in the world. Has multiple components.
 */
class Entity {
public:
	Entity(const LWOOBJID& objectID, const EntityInfo& info, User* parentUser = nullptr, Entity* parentEntity = nullptr);
	~Entity();

	void Initialize();

	bool operator==(const Entity& other) const;
	bool operator!=(const Entity& other) const;

	/**
	 * Getters
	 */

	const LWOOBJID& GetObjectID() const { return m_ObjectID; }

	const LOT GetLOT() const { return m_TemplateID; }

	Character* GetCharacter() const { return m_Character; }

	eGameMasterLevel GetGMLevel() const { return m_GMLevel; }

	uint8_t GetCollectibleID() const;

	Entity* GetParentEntity() const { return m_ParentEntity; }

	std::vector<std::string>& GetGroups() { return m_Groups; };

	Spawner* GetSpawner() const { return m_Spawner; }

	LWOOBJID GetSpawnerID() const { return m_SpawnerID; }

	// The spawner object that made this one (LWOOBJID_EMPTY when none); GetSpawnerID is what clients are told
	LWOOBJID GetSpawnerObjectID() const { return m_SpawnerObjectID; }

	// The object tells its spawner it died (NotifySpawnerOfDeath)
	void NotifySpawnerOfDeath() const;

	const LwoNameValue& GetSettings() const { return m_Settings; }

	// The object's stored config (a script's GetStoredConfigData): the config it was created with, plus what
	// SetStoredConfigData merges in later. The object's vars start as a copy of it; SetVar doesn't change it.
	const LwoNameValue& GetStoredConfig() const { return m_StoredConfig; }
	void SetStoredConfigData(const LwoNameValue& config);
	// The values a match kept for this map (MatchGetDataForPlayer finalValues): each goes into the stored config as
	// "matching.<key>"
	void ApplyMatchingConfig(const LwoNameValue& config);

	const LwoNameValue& GetNetworkSettings() const { return m_NetworkSettings; }

	bool GetIsDead() const;

	bool GetPlayerReadyForUpdates() const { return m_PlayerIsReadyForUpdates; }

	bool GetIsGhostingCandidate() const;
	void SetIsGhostingCandidate(bool value) { m_IsGhostingCandidate = value; };

	int8_t GetObservers() const;

	uint16_t GetNetworkId() const;

	// Cannot return nullptr.
	Entity* GetOwner() const;

	const NiPoint3& GetDefaultPosition() const;

	const NiQuaternion& GetDefaultRotation() const;

	float GetDefaultScale() const;

	NiPoint3 GetPosition() const;

	const NiQuaternion& GetRotation() const;

	const SystemAddress& GetSystemAddress() const;

	// Returns the collision group for this entity.
	// Because the collision group is stored on a base component, this will look for a physics component
	// then return the collision group from that.
	int32_t GetCollisionGroup() const;

	const NiPoint3& GetVelocity() const;

	/**
	 * Setters
	 */

	void SetCharacter(Character* value) { m_Character = value; }

	void SetGMLevel(eGameMasterLevel value);

	void SetOwnerOverride(LWOOBJID value);

	// An inventory item's own object (InventoryComponent keeps it): server only, never constructed to clients, which
	// build their own from the inventory
	bool IsInventoryItemObject() const { return m_IsInventoryItemObject; }
	void SetInventoryItemObject(const bool value) { m_IsInventoryItemObject = value; }

	// Placed in a scene file without a spawner (EntityInfo::sceneObject): every client loads it itself from the scene
	bool IsSceneObject() const { return m_IsSceneObject; }

	void SetPlayerReadyForUpdates() { m_PlayerIsReadyForUpdates = true; }

	void SetObservers(int8_t value);

	void SetNetworkId(uint16_t id);

	void SetPosition(const NiPoint3& position);

	void SetRotation(const NiQuaternion& rotation);

	void SetRespawnPos(const NiPoint3& position) const;

	void SetRespawnRot(const NiQuaternion& rotation) const;

	void SetVelocity(const NiPoint3& velocity);

	/**
	 * Component management
	 */

	Component* GetComponent(eReplicaComponentType componentID) const;

	template<typename T>
	T* GetComponent() const;

	template<typename... T>
	auto GetComponents() const;

	template<typename... T>
	auto GetComponentsMut() const;

	template<typename T>
	bool TryGetComponent(eReplicaComponentType componentId, T*& component) const;

	bool HasComponent(eReplicaComponentType componentId) const;

	void AddComponent(eReplicaComponentType componentId, Component* component);

	// A server Use: targetObject (this object when empty) is used by user, as a client's RequestUse uses it
	bool MsgUse(GameMessages::Use& msg);
	bool MsgRequestServerObjectInfo(GameMessages::NetGameMsgEvent<GameMessages::RequestServerObjectInfo>& event);
	// A player reports a model or a property (the Report Abuse window). Any object may be addressed (the client names the
	// reported object in the message); the reporter is always the player that sent it, so a client cannot report as another.
	bool MsgReportOffensiveModel(GameMessages::NetGameMsgEvent<GameMessages::ReportOffensiveModel>& event);
	bool MsgReportOffensiveProperty(GameMessages::NetGameMsgEvent<GameMessages::ReportOffensiveProperty>& event);
	// The modular build and brick by brick requests that name only the sender's own items: any object may be addressed,
	// they act only on the player that sent them.
	bool MsgModularBuildMoveAndEquip(GameMessages::NetGameMsgEvent<GameMessages::ModularBuildMoveAndEquip>& event);
	bool MsgModularBuildConvertModel(GameMessages::NetGameMsgEvent<GameMessages::ModularBuildConvertModel>& event);
	bool MsgUnUseBBBModel(GameMessages::NetGameMsgEvent<GameMessages::UnUseBBBModel>& event);
	bool MsgChildRemoved(GameMessages::ChildRemoved& msg);
	// The spawner object that made this one and the index of its node
	bool MsgGetSpawnedObjectSpawnerInfo(GameMessages::GetSpawnedObjectSpawnerInfo& msg);
	// A client's script fired an event at this object's server script (FireEventServerSide). The object's only handler
	// (the client's request protocol: one per object): a launchpad's "ZonePlayer" sends on the player it launched, an entrance's
	// "CancelLaunch" takes the player's rocket off, then the script hears of it (OnFireEventServerSide, not the
	// object's custom event triggers: those are for the server's own FireEvents). Only from a client the object was sent
	// to, never at another player, and never naming another player as the sender.
	bool MsgFireEventServerSide(GameMessages::NetGameMsgEvent<GameMessages::FireEventServerSide>& event);
	// A script's GetObjectsInGroup: the world's objects in the group, in ID order (ignoreSpawners: no spawner objects)
	bool MsgGetObjectsInGroup(GameMessages::GetObjectsInGroup& msg);
	bool MsgSetProximityRadius(GameMessages::SetProximityRadius& msg);
	bool MsgGetName(GameMessages::GetName& msg);
	bool MsgSetRotation(GameMessages::SetRotation& msg);
	bool MsgIsCharacter(GameMessages::IsCharacter& msg);
	bool MsgGetType(GameMessages::GetType& msg);
	// Not an internal build; the release pair of the client the server is made for (1.10)
	bool MsgGetVersioningInfo(GameMessages::GetVersioningInfo& msg);
	bool MsgGetParentObj(GameMessages::GetParentObj& msg);
	// Preconditions checked on this object (a script's; DLU has no precondition component of its own)
	bool MsgCheckListOfPreconditionsFromLua(GameMessages::CheckListOfPreconditionsFromLua& msg);
	bool MsgCheckPrecondition(GameMessages::CheckPrecondition& msg);
	// A script puts the object in a group or takes it out; an empty name does nothing
	bool MsgAddObjectToGroup(GameMessages::AddObjectToGroup& msg);
	// The owner (GetOwner: the owner override's owner, else the object itself)
	bool MsgGetItemOwner(GameMessages::GetItemOwner& msg);
	bool MsgGetInteractionDistance(GameMessages::GetInteractionDistance& msg);
	bool MsgHasComponentType(GameMessages::HasComponentType& msg);
	bool MsgCreatePositionString(GameMessages::CreatePositionString& msg);
	bool MsgGetCurrentSpeed(GameMessages::GetCurrentSpeed& msg);
	bool MsgGetGMLevel(GameMessages::GetGMLevel& msg);
	bool MsgGetLinearVelocity(GameMessages::GetLinearVelocity& msg);
	bool MsgRemoveObjectFromGroup(GameMessages::RemoveObjectFromGroup& msg);
	bool MsgFaceTarget(GameMessages::FaceTarget& msg);


	// This is expceted to never return nullptr, an assert checks this.
	CppScripts::Script* const GetScript() const;

	void Subscribe(LWOOBJID scriptObjId, CppScripts::Script* scriptToAdd, const std::string& notificationName);
	void Unsubscribe(LWOOBJID scriptObjId, const std::string& notificationName);

	/**
	 * A notification request on this object (a script's SendLuaNotificationRequest): every msgId message this object
	 * handles is passed on to script's OnNotification for requester. False (nothing added) when the same request
	 * (requester, message, script) is already there. Both objects keep a record: when either goes away the request
	 * goes with it.
	 */
	bool AddNotificationRequest(LWOOBJID requester, MessageType::Game msgId, CppScripts::Script* script);
	void CancelNotificationRequest(LWOOBJID requester, MessageType::Game msgId, CppScripts::Script* script);
	// How many notification requests are on this object (tests)
	uint32_t GetNotificationRequestCount() const { return static_cast<uint32_t>(m_NotificationRequests.size()); }
	// Cancels every request this object made through that script, on every target
	void CancelNotificationRequestsBy(CppScripts::Script* script);
	// Tells the scripts subscribed to "CelebrationCompleted" that this player's celebration ended
	void NotifyCelebrationCompleted();
	// Tells the scripts subscribed to this rail activator ("PlayerRailArrivedNotification") of a rider's arrival
	void NotifyPlayerRailArrived(const std::u16string& pathName, int32_t waypointNumber);

	void SetProximityRadius(float proxRadius, std::string name, uint32_t collisionGroup = 0);
	void SetProximityRadius(dpEntity* entity, std::string name);

	void AddChild(Entity* child);
	void RemoveChild(Entity* child);
	void RemoveParent();
	// SetParentObj's bookkeeping: leaves the old parent's children (it hears ChildDetached), joins the new one's (which hears ChildLoaded);
	// nullptr or itself: no parent
	void SetParentObj(Entity* parent);

	// Adds a timer to start next frame with the given name and time.
	void AddTimer(const std::string& name, float time);
	void AddCallbackTimer(float time, const std::function<void()> callback);
	bool HasTimer(const std::string& name);
	void CancelCallbackTimers();

	/**
	 * The object is leaving the world (the client's PreShutdown, for every component in the order they were made):
	 * a player is no longer listed as in the world, and each component lets go of what it holds there. Runs once:
	 * a player leaving runs it before their save (PlayerManager::LeaveWorld), any other object when it is deleted.
	 */
	void Preshutdown();
	void CancelAllTimers();
	void CancelTimer(const std::string& name);
	// Every timer of that name, running or starting next frame
	void CancelTimersNamed(const std::string& name);

	void AddToGroup(const std::string& group);
	// When the object joined a group, for listing a group in join order: groups it had from the start count from
	// its creation
	uint64_t GetGroupJoinOrder(const std::string& group) const;
	void RemoveFromGroup(const std::string& group);
	bool IsPlayer() const;

	std::unordered_map<eReplicaComponentType, Component*>& GetComponents() { return m_Components; } // TODO: Remove

	void WriteBaseReplicaData(RakNet::BitStream& outBitStream, eReplicaPacketType packetType);

	// Milliseconds since this object was created on this server (the construction's time_since_created_on_server).
	uint32_t GetTimeSinceCreatedMs() const {
		return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - m_CreationTime).count());
	}
	void WriteComponents(RakNet::BitStream& outBitStream, eReplicaPacketType packetType) const;
	void UpdateXMLDoc(tinyxml2::XMLDocument& doc);
	void Update(float deltaTime);

	// A player starts or stops seeing this object: its components' OnEnterScope / OnLeaveScope
	void OnEnterScope(Entity& player);
	void OnLeaveScope(Entity& player);

	// Events
	void OnCollisionProximity(LWOOBJID otherEntity, const std::string& proxName, const std::string& status);
	void OnCollisionPhantom(LWOOBJID otherEntity);
	void OnCollisionLeavePhantom(LWOOBJID otherEntity);

	// fromClient: a client's FireEventServerSide, which only goes to the scripts; a FireEvent sent on the server also
	// sets off the object's OnCustomEvent triggers
	void OnFireEventServerSide(Entity* sender, std::string args, int32_t param1 = -1, int32_t param2 = -1, int32_t param3 = -1, bool fromClient = false);
	// The zone is loaded (the zone control object; maxPlayersSoft: how many players the instance was started for)
	void OnZoneLoadedInfo(const GameMessages::ZoneLoadedInfo& info);

	// Sends NotifyObject (from sender) to every client and to this object's script
	void NotifyObject(Entity* sender, const std::string& name, int32_t param1 = 0, int32_t param2 = 0);

	// The client's RequestUse of this object by user: the INTERACT trigger and the script's OnUse (not for the mission
	// choice of a multi-interact use), then the components' RequestUse handlers.
	void RequestUse(const GameMessages::RequestUse& msg, Entity& user);
	// originator uses this object as if their client had sent RequestUse
	void OnUse(Entity* originator);

	void OnHitOrHealResult(Entity* attacker, int32_t damage);
	void OnHit(Entity* attacker);

	void OnZonePropertyEditBegin();
	void OnZonePropertyEditEnd();
	void OnZonePropertyModelPlaced(Entity* player);
	void OnZonePropertyModelPickedUp(Entity* player);
	void OnZonePropertyModelRemoved(Entity* player);
	void OnZonePropertyModelRemovedWhileEquipped(Entity* player);
	void OnActivityNotify(GameMessages::ActivityNotify& notify);
	void OnChildLoaded(GameMessages::ChildLoaded& childLoaded);
	void NotifyPlayerResurrectionFinished(GameMessages::PlayerResurrectionFinished& msg);

	// The object's script hears that player leaves its activity (canceled: the player asked to)
	void RequestActivityExit(LWOOBJID player, bool canceled);

	void Smash(const LWOOBJID source = LWOOBJID_EMPTY, const eKillType killType = eKillType::VIOLENT, const std::u16string& deathType = u"");
	// The object's death: its destroyable component's (DestroyableComponent::Die); an object without one hears it and
	// goes at once
	void Kill(Entity* murderer = nullptr, const eKillType killType = eKillType::SILENT);
	void AddQuickBuildCompleteCallback(const std::function<void(Entity* user)>& callback) const;
	void AddCollisionPhantomCallback(const std::function<void(Entity* target)>& callback);
	void AddDieCallback(const std::function<void()>& callback);
	// Runs the die callbacks once (they are cleared)
	void RunDieCallbacks();
	// Destroys the object now, or after `delay` seconds
	void ScheduleDestroy(float delay);

	void ScheduleKillAfterUpdate(Entity* murderer = nullptr);
	void TriggerEvent(eTriggerEventType event, Entity* optionalTarget = nullptr) const;
	void ScheduleDestructionAfterUpdate() { m_ShouldDestroyAfterUpdate = true; }

	const NiPoint3& GetRespawnPosition() const;
	const NiQuaternion& GetRespawnRotation() const;

	void Sleep() const;
	void Wake() const;
	bool IsSleeping() const;

	// Whether the object's script is still to have its OnStartup (from Initialize to the next frame)
	bool IsScriptStartupPending() const { return m_ScriptStartupPending; }
	// Initialize's last step: the script's OnStartup at the start of the next frame
	void ScheduleScriptStartup();

	/*
	 * Utility
	 */
	bool GetBoolean(const std::u16string& name) const;
	int32_t GetI32(const std::u16string& name) const;
	int64_t GetI64(const std::u16string& name) const;

	void SetBoolean(const std::u16string& name, bool value);
	void SetI32(const std::u16string& name, int32_t value);
	void SetI64(const std::u16string& name, int64_t value);

	bool HasVar(const std::u16string& name) const;

	template<typename T>
	const T& GetVar(const std::u16string& name) const;

	template<typename T>
	void SetVar(const std::u16string& name, T value);

	// Removes a var (a script's DeleteVar, or SetVar with nil)
	void RemoveVar(const std::u16string& name) { m_Settings.values.erase(name); }
	// Removes a network var on the server (clients keep theirs: an update never deletes)
	void RemoveNetworkVar(const std::u16string& name) { m_NetworkSettings.values.erase(name); }

	void SendNetworkVar(const std::string& data, const SystemAddress& sysAddr);

	template<typename T>
	void SetNetworkVar(const std::u16string& name, T value, const SystemAddress& sysAddr = UNASSIGNED_SYSTEM_ADDRESS);

	template<typename T>
	void SetNetworkVar(const std::u16string& name, std::vector<T> value, const SystemAddress& sysAddr = UNASSIGNED_SYSTEM_ADDRESS);

	template<typename T>
	void SetNetworkVar(const std::string& name, T value, const SystemAddress& sysAddr = UNASSIGNED_SYSTEM_ADDRESS);

	template<typename T>
	LwoNameValue::ValueType::iterator InsertNetworkVar(const std::u16string& name, T value);

	template<typename T>
	T GetNetworkVar(const std::u16string& name);

	/**
	 * Get the LDF value and cast it as T.
	 */
	template<typename T>
	T GetVarAs(const std::u16string& name) const;

	template<typename ComponentType, typename... VaArgs>
	ComponentType* AddComponent(VaArgs... args);

	/**
	 * Get the LDF value and convert it to a string.
	 */
	std::string GetVarAsString(const std::u16string& name) const;

	// Whether the construction sends this level config key to the client (a model's settings, or syncLDF)
	bool IsVarSentToClient(const std::u16string& name) const;

	// Whether the client has this config key: sent with the construction, or in the config of the zone spawner that
	// spawned the object, which the client copies into the object's (ObjectLoader2::DoObjectPreLoad)
	bool IsVarKnownToClient(const std::u16string& name) const;

	Entity* GetScheduledKiller() { return m_ScheduleKiller; }


	// Scale will only be communicated to the client when the construction packet is sent
	void SetScale(const float scale) { m_Scale = scale; };

	// How close a player must be to use the object (LWOGameObject::interactionDistance): the Objects row's, else 16,
	// over which the level's interaction_distance goes
	float GetInteractionDistance() const { return m_InteractionDistance; }

	// The precondition expression for using the object (LWOGameObject::CheckPrecondition), from the level config
	const std::u16string& GetCheckPrecondition() const { return m_CheckPrecondition; }
	// The client's SetPreconditions message
	void SetCheckPrecondition(const std::u16string& precondition) { m_CheckPrecondition = precondition; }

	// The object's world state (LWOGameObject::objectWorldState), from the level config's objectWorldState
	int32_t GetObjectWorldState() const { return m_ObjectWorldState; }

	// The client moves the object with its parent (LWOGameObject::updatesWithParentPosition), sent with the parent;
	// the spawn behavior's updatePositionWithParent sets it (live: the Engineer Personal Fortress, LOT 9479)
	void SetUpdatesWithParentPosition(const bool value) { m_UpdatesWithParentPosition = value; m_IsParentChildDirty = true; }

	// The zone scene the object was placed in (EntityInfo::scene), -1 when it came from none
	int32_t GetScene() const { return m_Scene; }

	void RegisterMsg(const MessageType::Game msgId, std::function<bool(GameMessages::GameMsg&)> handler, MsgOrder order = MsgOrder::Normal);

	bool HandleMsg(GameMessages::GameMsg& msg) const;

	// Whether any handler is registered for the message
	bool HasMsgHandler(const MessageType::Game msgId) const {
		const auto it = m_MsgHandlers.find(msgId);
		return it != m_MsgHandlers.end() && !it->second.empty();
	}

	// Provided a function that has a derived GameMessage as its only argument and returns a boolean,
	// this will register it as a handler for that message type. Casting is done automatically to the type 
	// of the message in the first argument. This object is expected to exist as long as the handler can be called.
	template<typename DerivedGameMsg>
	inline void RegisterMsg(bool (Entity::* handler)(DerivedGameMsg&)) {
		static_assert(std::is_base_of_v<GameMessages::GameMsg, DerivedGameMsg>, "DerivedGameMsg must inherit from GameMsg");
		const auto boundFunction = std::bind(handler, this, std::placeholders::_1);
		// This is the actual function that will be registered, which casts the base GameMsg to the derived type
		const auto castWrapper = [boundFunction](GameMessages::GameMsg& msg) {
			return boundFunction(static_cast<DerivedGameMsg&>(msg));
			};
		DerivedGameMsg msg;
		RegisterMsg(msg.msgId, castWrapper);
	}

	/**
	 * @brief The observable for player entity position updates.
	 */
	static Observable<Entity*, const PositionUpdate&> OnPlayerPositionUpdate;

private:

	// LWOGameObject::LoadTemplateData and LoadConfigData: the object's own data from its
	// Objects row and its level config
	void LoadTemplateData();
	void LoadConfigData();

	// ObjectLoader2::DoObjectPreLoad: what the components will be, before any is made
	ObjectLoadState DoObjectPreLoad();
	// ObjectLoader2::DoObjectComponentLoad: the components in the client's order, then the ones it adds after
	void DoObjectComponentLoad(ObjectLoadState& state);


	/**
	 * Get the LDF data.
	 */
	const LDFBaseData* const GetVarData(const std::u16string& name) const;
	template<typename T>
	LwoNameValue::ValueType::iterator InsertLnvData(LwoNameValue& lnv, const std::u16string& key, T value);
	void WriteLDFData(const LwoNameValue& ldf, RakNet::BitStream& outBitStream) const;
	LWOOBJID m_ObjectID;

	LOT m_TemplateID;

	LwoNameValue m_Settings;
	LwoNameValue m_StoredConfig;
	LwoNameValue m_NetworkSettings;

	NiPoint3 m_DefaultPosition;
	NiQuaternion m_DefaultRotation = QuatUtils::IDENTITY;
	float m_Scale;
	int32_t m_Scene = -1;

	Spawner* m_Spawner;
	LWOOBJID m_SpawnerID;

	bool m_HasSpawnerNodeID;
	uint32_t m_SpawnerNodeID;
	LWOOBJID m_SpawnerObjectID = LWOOBJID_EMPTY;
	int32_t m_SpawnerNodeIndex = -1;

	Character* m_Character;

	Entity* m_ParentEntity; //For spawners and the like
	std::vector<Entity*> m_ChildEntities;
	eGameMasterLevel m_GMLevel;
	std::vector<std::string> m_Groups;
	uint64_t m_CreationOrder{ 0 };
	std::map<std::string, uint64_t> m_GroupJoinOrder;
	uint16_t m_NetworkID;
	std::vector<std::function<void()>> m_DieCallbacks;
	std::vector<std::function<void(Entity* target)>> m_PhantomCollisionCallbacks;

	// The components by type, for GetComponent and HasComponent (the client walks its list for those; this is an index)
	std::unordered_map<eReplicaComponentType, Component*> m_Components;
	// Every component in the order it was made (the client's component list): loading, Run, scope, save, Preshutdown,
	// Shutdown and deletion walk it in that order
	std::vector<Component*> m_ComponentOrder;
	// Preshutdown has run
	bool m_IsPreshutdown = false;

	// Every component has had its Startup (the end of Initialize)
	bool m_ComponentsStarted = false;
	// Initialize has set the script's OnStartup going (for the next frame) and it has not run yet
	bool m_ScriptStartupPending = false;
	// Initialize is making the components (DoObjectComponentLoad); their config and save load after
	bool m_LoadingComponents = false;
	std::vector<EntityTimer> m_Timers;
	std::vector<EntityTimer> m_PendingTimers;
	std::vector<EntityCallbackTimer> m_CallbackTimers;
	std::vector<EntityCallbackTimer> m_PendingCallbackTimers;

	bool m_ShouldDestroyAfterUpdate = false;

	LWOOBJID m_OwnerOverride;

	Entity* m_ScheduleKiller;

	bool m_PlayerIsReadyForUpdates = false;

	bool m_IsGhostingCandidate = false;
	bool m_IsInventoryItemObject = false;
	bool m_IsSceneObject = false;

	int8_t m_Observers = 0;

	bool m_IsParentChildDirty = true;
	bool m_UpdatesWithParentPosition = false;
	float m_InteractionDistance = 16.0f;
	std::u16string m_CheckPrecondition;
	int32_t m_ObjectWorldState = 0;

	// When this object was created on this server. Construction sends its age from this, as live did.
	std::chrono::steady_clock::time_point m_CreationTime = std::chrono::steady_clock::now();

	bool m_IsSleeping = false;

	// objectID of receiver and map of notification name to script
	std::map<LWOOBJID, std::map<std::string, CppScripts::Script*>> m_Subscriptions;

	// Notification requests on this object, and the objects this object made requests on
	struct NotificationRequest {
		LWOOBJID requester;
		MessageType::Game msgId;
		CppScripts::Script* script;
		bool operator==(const NotificationRequest&) const = default;
	};
	std::vector<NotificationRequest> m_NotificationRequests;
	std::vector<LWOOBJID> m_NotificationTargets;
	// Drops every request requester made on this object / forgets target in this object's records
	void DropNotificationRequestsFrom(LWOOBJID requester);
	void ForgetNotificationTarget(LWOOBJID target);
	void NotifyRequesters(GameMessages::GameMsg& msg) const;

	// Each message's handlers in the order they registered: the object's own, then its components' in load order
	// (LWOGameObject::registeredGameMessages)
	struct MsgHandler {
		MsgOrder order;
		std::function<bool(GameMessages::GameMsg&)> handler;
	};
	std::unordered_map<MessageType::Game, std::vector<MsgHandler>> m_MsgHandlers;
};

/**
 * Template definitions.
 */

template<typename T>
bool Entity::TryGetComponent(const eReplicaComponentType componentId, T*& component) const {
	const auto& index = m_Components.find(componentId);

	if (index == m_Components.end()) {
		component = nullptr;

		return false;
	}

	component = dynamic_cast<T*>(index->second);

	return true;
}

template <typename T>
T* Entity::GetComponent() const {
	return dynamic_cast<T*>(GetComponent(T::ComponentType));
}


template<typename T>
const T& Entity::GetVar(const std::u16string& name) const {
	const auto* const data = GetVarData(name);

	if (data == nullptr) {
		return LDFData<T>::Default;
	}

	auto* typed = dynamic_cast<const LDFData<T>* const>(data);

	if (typed == nullptr) {
		return LDFData<T>::Default;
	}

	return typed->GetValue();
}

template<typename T>
T Entity::GetVarAs(const std::u16string& name) const {
	const auto data = GetVarAsString(name);

	return GeneralUtils::TryParse<T>(data).value_or(LDFData<T>::Default);
}

template<typename T>
void Entity::SetVar(const std::u16string& name, T value) {
	InsertLnvData<T>(m_Settings, name, value);
}

template<typename T>
LwoNameValue::ValueType::iterator Entity::InsertLnvData(LwoNameValue& lnv, const std::u16string& key, T value) {
	auto itr = lnv.values.find(key);
	if (itr != lnv.values.end()) {
		auto* lnvCast = dynamic_cast<LDFData<T>*>(itr->second.get());
		if (!lnvCast) {
			// Is of different type
			itr->second = std::make_unique<LDFData<T>>(key, value);
		} else {
			// Is the same type and exists
			lnvCast->SetValue(value);
		}
	} else {
		// Doesn't exist
		itr = lnv.values.insert_or_assign(key, std::make_unique<LDFData<T>>(key, value)).first;
	}

	return itr;
}

template<typename T>
LwoNameValue::ValueType::iterator Entity::InsertNetworkVar(const std::u16string& name, T value) {
	return InsertLnvData<T>(m_NetworkSettings, name, value);
}

template<typename T>
void Entity::SetNetworkVar(const std::u16string& name, T value, const SystemAddress& sysAddr) {
	const auto itr = InsertNetworkVar<T>(name, value);

	SendNetworkVar(itr->second->GetString(), sysAddr);
}

template<typename T>
void Entity::SetNetworkVar(const std::string& name, T value, const SystemAddress& sysAddr) {
	SetNetworkVar(GeneralUtils::UTF8ToUTF16(name), value, sysAddr);
}

template<typename T>
void Entity::SetNetworkVar(const std::u16string& name, std::vector<T> values, const SystemAddress& sysAddr) {
	std::stringstream updates;
	auto index = 1;

	for (const auto& value : values) {
		const auto& indexedName = name + u"." + GeneralUtils::to_u16string(index);
		const auto itr = InsertNetworkVar<T>(indexedName, value);
		updates << itr->second->GetString();
		if (index != values.size()) {
			updates << "\n";
		}

		index++;
	}

	SendNetworkVar(updates.str(), sysAddr);
}

template<typename T>
T Entity::GetNetworkVar(const std::u16string& name) {
	T toReturn = LDFData<T>::Default;

	const auto itr = m_NetworkSettings.values.find(name);
	if (itr != m_NetworkSettings.values.cend()) {
		auto* cast = dynamic_cast<LDFData<T>*>(itr->second.get());
		if (cast) toReturn = cast->GetValue();
	}

	return toReturn;
}

/**
 * @brief Adds a component of type ComponentType to this entity and forwards the arguments to the constructor.
 *
 * @tparam ComponentType The component class type to add. Must derive from Component.
 * @tparam VaArgs The argument types to forward to the constructor.
 * @param args The arguments to forward to the constructor. The first argument passed to the ComponentType constructor will be this entity.
 * @return ComponentType* The added component. Will never return null.
 */
template<typename ComponentType, typename... VaArgs>
inline ComponentType* Entity::AddComponent(VaArgs... args) {
	static_assert(std::is_base_of_v<Component, ComponentType>, "ComponentType must be a Component");
	// Frame timing: each component type's construction (loading a character's XML is in some of them)
	Profiler::Scope profile(Profiler::COMPONENT, static_cast<uint64_t>(ComponentType::ComponentType));

	// Get the component if it already exists, or default construct a nullptr
	auto*& componentToReturn = m_Components[ComponentType::ComponentType];

	// If it doesn't exist, create it and forward the arguments to the constructor
	if (!componentToReturn) {
		componentToReturn = new ComponentType(this, std::forward<VaArgs>(args)...);
		m_ComponentOrder.push_back(componentToReturn);
	} else {
		// In this case the block is already allocated and ready for use
		// so we use a placement new to construct the component again as was requested by the caller.
		// Placement new means we already have memory allocated for the object, so this just calls its constructor again.
		// This is useful for when we want to create a new object in the same memory location as an old one.
		componentToReturn->~Component();
		new(componentToReturn) ComponentType(this, std::forward<VaArgs>(args)...);
	}

	// The client's load steps for a new component (DoObjectComponentLoad: the allocator reads the CDClient row, then
	// PrepareConfigData); one added after the object started up starts up at once
	componentToReturn->LoadDataFromTemplate();
	componentToReturn->PrepareConfigData();
	// While the object loads, its config, save and startup come after every component exists
	// (LWOGameObject::MakeReadyForSerialization), in the order the components were made
	if (!m_LoadingComponents) {
		componentToReturn->LoadConfigData();
		if (m_ComponentsStarted) componentToReturn->Startup();
	}

	// Finally return the created or already existing component.
	// Because of the assert above, this should always be a ComponentType* but I need a way to guarantee the map cannot be modifed outside this function
	// To allow a static cast here instead of a dynamic one.
	return dynamic_cast<ComponentType*>(componentToReturn);
}

template<typename... T>
auto Entity::GetComponents() const {
	return GetComponentsMut<const T...>();
}

template<typename... T>
auto Entity::GetComponentsMut() const {
	return std::tuple{ GetComponent<T>()... };
}

#pragma once

#include "ePropertyPrivacyOption.h"
#include <chrono>
#include <map>
#include <set>
#include "Entity.h"
#include "Component.h"
#include "eReplicaComponentType.h"
#include "LDFFormat.h"
#include "PropertyReputationRules.h"

class Item;
class dNavMesh;

namespace GameMessages {
	struct PlayerExit;
	struct DownloadPropertyData;
	struct SetPropertyAccess;
	struct UpdatePropertyOrModelForFilterCheck;
	struct RequestLeaveProperty;
	struct RenewProperty;
	struct PropertyModerationAction;
	struct QueryPropertyData;
	struct UpdatePropertyPerformanceCost;
	struct StartBuildingWithItem;
	struct DoneArrangingWithItem;
	struct SetBuildMode;
}

/**
 * Main component that handles interactions with a property, generally the plaques you see on properties.
 */
class PropertyManagementComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PROPERTY_MANAGEMENT;
	PropertyManagementComponent(Entity* parent, const int32_t componentID);
	~PropertyManagementComponent() override;
	static PropertyManagementComponent* Instance();

	/**
	 * Whether the player can build on this property: its owner, or with property_bff_build a best friend of the owner
	 * while the owner is building (and, once in build mode, until they leave it)
	 */
	bool CanBuild(const Entity& player) const;

	// A player finished loading into this world: looks up whether they are a best friend of the owner
	void OnPlayerLoaded(Entity& player);

	// Whether this world's property is a Headspace (its PropertyTemplate row has type 3)
	bool IsHeadspace() const;

	/**
	 * A player arrives in this world, before it is sent to them. A Headspace has no vendor to rent it from: the first
	 * entry of the player whose property clone this instance is claims it for them, and the property data they then
	 * ask for already names them the owner. With rent on, the claim pays the first rent of the template (its
	 * minimumPrice, for rentDuration x durationType) as PropertyRent charges it; a player who can't pay claims
	 * nothing. Nothing happens on any other property, on a Headspace that has an owner, or for a player on someone
	 * else's clone.
	 */
	void OnPlayerArriving(Entity& player);

	// A player left this world: ends their building and updates who else can build
	void OnPlayerRemoved(Entity& player);
	bool MsgPlayerExit(GameMessages::PlayerExit& msg);

	// Tells every player whose right to build changed (CanBuild) and ends building for those who lost it
	void UpdateBuildRights();

	/**
	 * Event handler for when an entity requests information about this property, will send back whether it's owned, etc.
	 * @param originator the entity that triggered the event
	 * @param sysAddr the address to send game message responses to
	 * @param author optional explicit ID for the property, if not set defaults to the originator
	 */
	void OnQueryPropertyData(Entity* originator, const SystemAddress& sysAddr, LWOOBJID author = LWOOBJID_EMPTY);

	/**
	 * Handles a RequestUse, telling the client who owns this property, etc.
	 * @param originator the entity that triggered the event
	 */
	bool OnRequestUse(GameMessages::RequestUseEvent& event);

	/**
	 * Sets the owner of this property
	 * @param value the owner to set
	 */
	void SetOwnerId(LWOOBJID value);

	/**
	 * Returns the ID of the owner of this property
	 * @return the ID of the owner of this property
	 */
	LWOOBJID GetOwnerId() const;

	/**
	 * Returns the owner of this property
	 * @return the owner of this property
	 */
	Entity* GetOwner() const;

	/**
	 * sets the owner of this property
	 * @param value the owner to set
	 */
	void SetOwner(Entity* value);

	/**
	 * Returns the paths that this property has
	 * @return the paths that this property has
	 */
	/**
	 * The world a player who leaves the property goes to: the one its launch pad launches to
	 */
	LWOMAPID GetReturnZone() const;

	/**
	 * A player asked to leave the property (RequestLeaveProperty): they go to the return zone
	 */
	void OnRequestLeaveProperty(Entity& player) const;

	/**
	 * The owner pressed the plaque's Renew (RenewProperty): one more term of the template's rent is paid from their
	 * coins (PropertyRent::Renew). The plaque is answered with RenewPropertyResult: the result (false when they can't
	 * pay), the new due date and their coins.
	 */
	void OnRenewProperty(Entity& player);

	// Whether the property's lease has expired (rent on): disabled, private, and the owner can't edit it until renewed
	bool IsLeaseExpired() const { return leaseExpired; }

	// The lease is checked again (every minute, and after a Renew): expiring it, or enabling the property again
	void CheckLease();

	// An owner trying to edit an expired property is told why (PRECONDITION_CANT_EDIT_PROPERTY_EXPIRED). True when refused
	bool RefuseExpiredEdit(const Entity& player) const;

	// A player asked for who may visit (SetPropertyAccess) or for a new name and description (the property's
	// UpdatePropertyOrModelForFilterCheck): only the owner decides. A best friend who builds sees the owner's plaque too.
	// False when the player is not the owner.
	bool OnSetPropertyAccess(const Entity& player, uint8_t accessType);
	bool OnUpdatePropertyDetails(const Entity& player, const std::u16string& name, const std::u16string& description);

	// The client's messages to the plaque: to set who may visit, to leave (a visitor, when the owner starts building)
	// and to rename the property. Any player of the world is heard; the owner rules above apply.
	bool MsgSetPropertyAccess(GameMessages::NetGameMsgEvent<GameMessages::SetPropertyAccess>& event);
	bool MsgUpdatePropertyOrModelForFilterCheck(GameMessages::NetGameMsgEvent<GameMessages::UpdatePropertyOrModelForFilterCheck>& event);
	bool MsgRequestLeaveProperty(GameMessages::NetGameMsgEvent<GameMessages::RequestLeaveProperty>& event);
	bool MsgRenewProperty(GameMessages::NetGameMsgEvent<GameMessages::RenewProperty>& event);

	// The owner started editing a property whose moderation status is not 0 and asks for it to be 0 again. Only for the
	// character that sent it, on a property it may edit. Nothing is stored here and nothing is answered: moderators
	// decide on a property from the dashboard, and the approval of an edited property is taken back when the edit ends.
	bool MsgPropertyModerationAction(GameMessages::NetGameMsgEvent<GameMessages::PropertyModerationAction>& event);

	// A player of the world asks for the property's data (the plaque is asked as the world loads in): it is sent to that player
	bool MsgQueryPropertyData(GameMessages::NetGameMsgEvent<GameMessages::QueryPropertyData>& event);

	// The editor reports what the property costs to run (the performance cost the property browser shows): only a player who
	// can build here reports it, and only the owner's own property in the owner's world stores it
	bool MsgUpdatePropertyPerformanceCost(GameMessages::NetGameMsgEvent<GameMessages::UpdatePropertyPerformanceCost>& event);

	// The player picked what to build with at the plaque (StartBuildingWithItem). Only a player that can build here is
	// answered (StartArrangingWithItem), and from then on the plaque has them arranging until they leave it.
	bool MsgStartBuildingWithItem(GameMessages::NetGameMsgEvent<GameMessages::StartBuildingWithItem>& event);

	// The player picked something new to arrange, or left (DoneArrangingWithItem): what they built with goes back to their
	// models, and only a player that is arranging here starts again
	bool MsgDoneArrangingWithItem(GameMessages::NetGameMsgEvent<GameMessages::DoneArrangingWithItem>& event);

	// The player started or stopped building (the client's SetBuildMode): they name themselves, and going in needs that
	// they may build here and that the plaque started arranging for them. They alone are told.
	bool MsgSetBuildMode(GameMessages::NetGameMsgEvent<GameMessages::SetBuildMode>& event);

	// Whether the plaque answered this player's start of building and they have not left it since
	bool IsArranging(const Entity& player) const { return arranging.contains(player.GetObjectID()); }
	void EndArranging(const Entity& player) { arranging.erase(player.GetObjectID()); }

	// The plot's boundary path, each point on the ground under it (GroundPath): what DownloadPropertyData sends and the
	// bounds checks use
	std::vector<NiPoint3> GetPaths() const;

	// How far above or below a path point the ground is searched for
	static constexpr float GROUND_SEARCH_HEIGHT = 512.0f;

	/**
	 * The path with each point moved to the walkable ground of the navmesh under or over it. The client's build ceiling
	 * is the path's lowest point plus maxBuildHeight, so a path drawn above or below the terrain moves the whole build
	 * space. Stock paths already lie on the ground and keep their heights. Points with no ground (or no navmesh) keep
	 * theirs.
	 */
	static std::vector<NiPoint3> GroundPath(const std::vector<NiPoint3>& path, const dNavMesh* navMesh);

	/**
	 * Whether a model may be put down at this position: inside the plot's boundary path and under its build height, as
	 * the client tests a box against the same data (PropertyBounds). Models already placed are never tested.
	 */
	bool IsInsidePlot(const NiPoint3& position) const;

	/**
	 * Returns the privacy options for this property
	 * @return the privacy options for this property
	 */
	PropertyPrivacyOption GetPrivacyOption() const;

	/**
	 * Updates the privacy option for this property
	 * @param value the privacy option to set
	 */
	void SetPrivacyOption(PropertyPrivacyOption value);

	/**
	 * Updates information of this property, saving it to the database
	 * @param name the name to set for the property
	 * @param description the description to set for the property
	 */
	void UpdatePropertyDetails(std::string name, std::string description);

	/**
	 * Makes this property owned by the passed player ID, storing it in the database
	 * @param playerId the ID of the entity that claimed the property
	 *
	 * @return If the claim is successful return true.
	 */
	bool Claim(LWOOBJID playerId);

	/**
	 * Event triggered when a player who can build starts building. The first one to start (the owner) makes the property
	 * private, pauses the models and sends away the players who can't build.
	 */
	void OnStartBuilding(Entity& builder);

	/**
	 * Event triggered when a builder finished building. When the last one finishes the property is re-applied for
	 * moderation, gets its privacy back and the models run again.
	 */
	void OnFinishBuilding(const Entity& builder);

	/**
	 * Places a model from the builder's inventory on the property
	 * @param builder the player placing the model
	 * @param id the ID of the model item to place
	 * @param position the position to place the model on
	 * @param rotation the rotation to place the model on
	 */
	void UpdateModelPosition(Entity& builder, LWOOBJID id, NiPoint3 position, NiQuaternion rotation);

	/**
	 * Takes a model off the property, into the inventory of the player who placed it
	 * @param builder the player taking the model off
	 * @param id the ID of the model to delete
	 * @param deleteReason the reason of the deletion, e.g. picked up or destroyed (in case of UGC)
	 */
	void DeleteModel(Entity& builder, LWOOBJID id, int deleteReason);

	/**
	 * Spawns a model on the property and records it in the property's models (not yet saved)
	 * @param lot the model object's LOT (14 for a brick built model)
	 * @param modelId the model's id in properties_contents (its UGID)
	 * @param config extra config for the model object
	 * @param placedBy the player who placed it
	 */
	Entity* SpawnModel(LOT lot, LWOOBJID modelId, const NiPoint3& position, const NiQuaternion& rotation, const LwoNameValue& config, LWOOBJID placedBy);

	/**
	 * The config a placed model object spawns with, as live: its UGID (userModelID), propertyObjectID,
	 * componentWhitelist, its model type (the saved one, else DefaultModelType) and, only when it has behaviors (the config's userModelBehaviors), their
	 * count (modelBehaviors). The client makes a model with modelBehaviors updatable with dynamic physics, one
	 * without keyframed; ModelComponent keeps the motion state the same way
	 * @param lot the model object's LOT (14 for a brick built model)
	 * @param modelId the model's id in properties_contents (its UGID)
	 * @param modelType the model type the behavior editor gave it, if any (properties_contents.model_type)
	 */
	static void InsertModelConfig(LwoNameValue& config, LOT lot, LWOOBJID modelId, std::optional<int32_t> modelType = std::nullopt);

	// The behavior editor gave a placed model a model type (modelTypeChanged): it is sent in the model's config from
	// now on and saved with the model
	void SetModelType(Entity& model, int32_t modelType);

	// The model type of a model never given one in the behavior editor (live: -1 on premade models, standard (2) on
	// brick built ones); the client turns animation on for any type but standard
	static int32_t DefaultModelType(LOT lot);

	// The model type a model item is placed with: its userModelPhysicsType (live kept the placed model's type there),
	// -1 read as standard (2), as the client reads a placed model's -1; none when the item has none
	static std::optional<int32_t> PlacedModelType(const LwoNameValue& itemConfig);

	// The userModelPhysicsType a model picked up keeps in its item: its model type (the saved one, else the default)
	static int32_t ItemPhysicsType(const Entity& model);

	// The behaviors in a userModelBehaviors list (ids other than 0, as ModelComponent::LoadBehaviors loads them)
	static uint32_t BehaviorCount(const std::string& userModelBehaviors);

	/**
	 * Places a model item of the builder's on the property, uses the item up and saves the property
	 * @return the placed model's id, or LWOOBJID_EMPTY if it could not be placed
	 */
	LWOOBJID PlaceModelFromItem(const Entity& builder, Item& item, const NiPoint3& position, const NiQuaternion& rotation);

	// The player who placed a model (by its id in properties_contents); the owner for models placed before this was kept
	LWOOBJID GetPlacedBy(LWOOBJID modelId) const;

	// GetModelsOnProperty with every model on the property
	void SendModelsOnProperty() const;

	/**
	 * Updates whether or not this property is approved by a moderator
	 * @param value true if the property should be approved, false otherwise
	 */
	void UpdateApprovedStatus(bool value, const std::string& rejectionReason = "");

	// A moderator decided on this property from the dashboard (already saved): keep this world's copy in step
	void ApplyModeration(bool approved, const std::string& reason);

	/**
	 * Loads all the models on this property from the database
	 */
	void Load();

	/**
	 * Saves all the models from this property to the database
	 */
	void Save();

	/**
	 * Adds a model to the cache of models
	 * @param modelId the ID of the model
	 * @param spawnerId the ID of the object that spawned the model
	 */
	void AddModel(LWOOBJID modelId, LWOOBJID spawnerId);

	/**
	 * Returns all the models on this property, indexed by property ID, containing their spawn objects
	 * @return all the models on this proeprty
	 */
	const std::map<LWOOBJID, LWOOBJID>& GetModels() const;

	// Whether a model object (by its object id) is on this property
	bool HasModel(LWOOBJID modelId) const { return models.contains(modelId); }

	LWOCLONEID GetCloneId() { return clone_Id; };

	LWOOBJID GetId() const noexcept { return propertyId; }

	// Reputation visitors just gave (the database is updated by TickReputation), so property data shows it
	void AddReputation(uint32_t points) { reputation += points; }
	uint32_t GetReputation() const noexcept { return reputation; }

	// Visitors earn the property reputation once a minute (PropertyReputation.h; the rules are in
	// PropertyReputationRules.h). Only the property this world is for follows its visitors.
	void Run(float deltaTime) override;

	// The minute's work when `now` is a minute after the last: who is visiting, what they earned and what is written
	void TickReputation(std::chrono::steady_clock::time_point now);


	void OnChatMessageReceived(const std::string& sMessage, const LWOOBJID sender) const;

	/**
	 * Live updates (docs/LiveUpdate.md): a new instance of this property is about to load it from the database. Takes
	 * everyone out of build mode, saves, and from then on nobody can build or claim it here and it is never saved again,
	 * so the new instance's saves can't be overwritten by this one.
	 */
	void FreezeForHandOff();

	// The hand-off was called off before anyone went to the new instance: building and saving work again
	void Unfreeze();

	bool IsFrozen() const noexcept { return frozen; }

	// Players in build mode here now
	size_t GetBuilderCount() const noexcept { return builders.size(); }
private:
	// Logs where the zone's property path differs from its PropertyTemplate row (which the server uses)
	static void LogPropertyPathMismatches(uint32_t mapId);
	// Sends the property's data to one player; a player who can build is told they own it, which is the client's only
	// check before editing (the owner's name stays the owner's)
	void SendPropertyData(const Entity& player, const GameMessages::DownloadPropertyData& message);

	// Whether the player is a best friend of the owner (looked up the first time)
	bool IsBestFriend(LWOOBJID player) const;

	// OnFinishBuilding without updating who can build; false if they weren't building
	bool EndBuilding(const Entity& builder);

	/**
	 * This
	 */
	static PropertyManagementComponent* instance;

	// Handed off to a new instance for a live update (FreezeForHandOff)
	bool frozen = false;

	// The lease expired (PropertyRent::IsExpired), checked on load and every minute
	bool leaseExpired = false;

	void CheckLeaseLater();
	// Makes an expired property private and, with property_rent_return_models, mails its models back
	void ExpireLease();
	// Every placed model is mailed back to its placer and taken off the property
	void ReturnModels();

	/**
	 * The ID of the owner of this property
	 */
	LWOOBJID owner = LWOOBJID_EMPTY;

	/**
	 * The LOT of this console
	 */
	uint32_t templateId = 0;

	/**
	 * The unique ID for this property, if it's owned
	 */
	LWOOBJID propertyId = LWOOBJID_EMPTY;

	/**
	 * The time since this property was claimed
	 */
	uint64_t claimedTime = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();

	/**
	 * The models that are placed on this property
	 */
	std::map<LWOOBJID /* ObjectID */, LWOOBJID /* SpawnerID */> models = {};

	/**
	 * The name of this property
	 */
	std::string propertyName = "";

	/**
	 * The clone ID of this property
	 */
	LWOCLONEID clone_Id = 0;

	/**
	 * Whether a moderator was requested
	 */
	bool moderatorRequested = false;

	/**
	 * The rejection reason for the property
	 */
	std::string rejectionReason = "";

	/**
	 * The description of this property
	 */
	std::string propertyDescription = "";

	/**
	 * The reputation of this property
	 */
	uint32_t reputation = 0;

	/**
	 * The last time this property was updated
	 */
	uint32_t LastUpdatedTime = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();

	/**
	 * Determines which players may visit this property
	 */
	PropertyPrivacyOption privacyOption = PropertyPrivacyOption::Private;

	/**
	 * The privacy setting before it was changed, saved to set back after a player finishes building
	 */
	PropertyPrivacyOption originalPrivacyOption = PropertyPrivacyOption::Private;

	// Whether each player on the property is a best friend of the owner, looked up once per player (again when the
	// owner changes)
	mutable std::map<LWOOBJID, bool> bestFriends;

	// Whether each player on the property was last told they can build (see SendPropertyData)
	std::map<LWOOBJID, bool> sentBuildRights;

	// Players the plaque answered a start of building (StartBuildingWithItem) and that have not left arranging since
	std::set<LWOOBJID> arranging;

	// Players building right now
	std::set<LWOOBJID> builders;

	// Who placed each model, by its id in properties_contents (LWOOBJID_EMPTY: the owner)
	std::map<LWOOBJID, LWOOBJID> placedBy;

	// A visitor being followed for reputation, one per account
	struct ReputationVisitor {
		LWOOBJID playerId{};
		PropertyReputationRules::Visit visit;
		PropertyReputationRules::Position last;
		bool eligible{};
		int64_t pendingSeconds{};
	};

	// The reputation tick: when it last ran, whose property it follows, the day's total and the visitors by account
	std::chrono::steady_clock::time_point reputationLastTick{};
	LWOOBJID reputationPropertyId{};
	uint32_t reputationOwnerAccount{};
	std::set<uint32_t> reputationLinked;
	uint32_t reputationDay{};
	int64_t reputationToday{};
	std::map<uint32_t, ReputationVisitor> reputationVisitors;

	// Loads who owns the property and which accounts are linked to the owner's
	void LoadReputationOwner();
	// Writes what a visitor gave the property (points) and the time they spent since the last write
	void FlushReputation(uint32_t accountId, ReputationVisitor& visitor, int64_t points);
};

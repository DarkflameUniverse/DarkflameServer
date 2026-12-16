#include "dCommonVars.h"
#include "ChatServerLink.h"
#include "ChatPackets.h"
#include "Entity.h"
#include "EconomyLedger.h"
#include "CDClientManager.h"
#include "Game.h"
#include "Logger.h"
#include <functional>
#include "CDDestructibleComponentTable.h"
#include "CDClientDatabase.h"
#include <sstream>
#include <array>
#include "dServer.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ReceivedMsg.h"
#include "MovementMessages.h"
#include "ObjectMessages.h"
#include "PlayerMessages.h"
#include "ScriptMessages.h"
#include "Preconditions.h"
#include "CombatMessages.h"
#include "ActivityMessages.h"
#include "EntityManager.h"
#include "dZoneManager.h"
#include "Zone.h"
#include "Spawner.h"
#include "SpawnerMessages.h"
#include "UserManager.h"
#include "dpWorld.h"
#include "LUTriggers.h"
#include "User.h"
#include "EntityTimer.h"
#include "EntityCallbackTimer.h"
#include "Loot.h"
#include "eMissionTaskType.h"
#include "eTriggerEventType.h"
#include "eObjectBits.h"
#include "PositionUpdate.h"
#include "MessageType/Chat.h"
#include "PlayerManager.h"

//Component includes:
#include "Component.h"
#include "ControllablePhysicsComponent.h"
#include "RenderComponent.h"
#include "MultiZoneEntranceComponent.h"
#include "CharacterComponent.h"
#include "DestroyableComponent.h"
#include "BuffComponent.h"
#include "BouncerComponent.h"
#include "InventoryComponent.h"
#include "LevelProgressionComponent.h"
#include "PlayerForcedMovementComponent.h"
#include "ScriptComponent.h"
#include "SkillComponent.h"
#include "SimplePhysicsComponent.h"
#include "SwitchComponent.h"
#include "PhantomPhysicsComponent.h"
#include "RigidbodyPhantomPhysicsComponent.h"
#include "MovingPlatformComponent.h"
#include "MissionComponent.h"
#include "MissionOfferComponent.h"
#include "QuickBuildComponent.h"
#include "BuildBorderComponent.h"
#include "PropertyMessages.h"
#include "BuildingMessages.h"
#include "PlayerReports.h"
#include "MovementAIComponent.h"
#include "VendorComponent.h"
#include "DonationVendorComponent.h"
#include "RocketLaunchpadControlComponent.h"
#include "PropertyComponent.h"
#include "BaseCombatAIComponent.h"
#include "PropertyManagementComponent.h"
#include "PropertyVendorComponent.h"
#include "ProximityMonitorComponent.h"
#include "PropertyEntranceComponent.h"
#include "ModelComponent.h"
#include "ZCompression.h"
#include "PetComponent.h"
#include "HavokVehiclePhysicsComponent.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"
#include "ModuleAssemblyComponent.h"
#include "RacingControlComponent.h"
#include "SoundTriggerComponent.h"
#include "ShootingGalleryComponent.h"
#include "RailActivatorComponent.h"
#include "LUPExhibitComponent.h"
#include "RacingSoundTriggerComponent.h"
#include "TriggerComponent.h"
#include "eGameMasterLevel.h"
#include "eReplicaComponentType.h"
#include "eReplicaPacketType.h"
#include "MiniGameControlComponent.h"
#include "CollectibleComponent.h"
#include "ItemComponent.h"
#include "MinifigComponent.h"
#include "PropertyPlaqueComponent.h"
#include "RollerComponent.h"
#include "GateRushComponent.h"
#include "FactionTriggerComponent.h"
#include "RacingStatsComponent.h"
#include "RocketLandingComponent.h"
#include "MountControlComponent.h"
#include "PetCreatorComponent.h"
#include "HFLightDirectionGadgetComponent.h"
#include "SpawnerComponent.h"
#include "BBBComponent.h"
#include "ExhibitComponent.h"
#include "PathfindingComponent.h"
#include "PhysicsSystemComponent.h"
#include "VehiclePhysicsComponent.h"
#include "ProjectilePhysicsComponent.h"
#include "GenericActivatorComponent.h"
#include "ShowcaseModelHandlerComponent.h"
#include "CustomBuildAssemblyComponent.h"
#include "PackageComponent.h"
#include "ChoiceBuildComponent.h"
#include "ChangelingComponent.h"
#include "SpringpadComponent.h"
#include "ModelBuilderComponent.h"
#include "ArcadeComponent.h"
#include "CraftingComponent.h"
#include "ModuleComponent.h"
#include "BlueprintComponent.h"
#include "ChestComponent.h"
#include "RebuildActivatorComponent.h"
#include "BuildControllerComponent.h"
#include "ModularBuildComponent.h"
#include "PlatformBoundaryComponent.h"
#include "CullingPlaneComponent.h"
#include "SoundAmbient3DComponent.h"
#include "SoundAmbient2DComponent.h"
#include "SoundRepeaterComponent.h"
#include "GhostComponent.h"
#include "AchievementVendorComponent.h"
#include "VanityUtilities.h"
#include "ObjectIDManager.h"
#include "ePlayerFlag.h"
#include "FlagComponent.h"
#include "PetControlComponent.h"
#include "TeamsComponent.h"
#include "TradeComponent.h"
#include "PlayerPetTamingComponent.h"
#include "PropertyEditorComponent.h"

// Table includes
#include "CDComponentsRegistryTable.h"
#include "CDCurrencyTableTable.h"
#include "CDMovementAIComponentTable.h"
#include "CDProximityMonitorComponentTable.h"
#include "CDRebuildComponentTable.h"
#include "CDObjectSkillsTable.h"
#include "CDObjectsTable.h"
#include "CDScriptComponentTable.h"
#include "CDSkillBehaviorTable.h"
#include "CDZoneTableTable.h"

#include "StringifiedEnum.h"

#include <algorithm>
#include <ranges>
#include "InventoryMessages.h"
#include "ActivityMessages.h"

Observable<Entity*, const PositionUpdate&> Entity::OnPlayerPositionUpdate;

namespace {
	// Creation and group joins, in order (main thread only)
	uint64_t g_JoinCounter = 0;
}

Entity::Entity(const LWOOBJID& objectID, const EntityInfo& info, User* parentUser, Entity* parentEntity) {
	m_CreationOrder = ++g_JoinCounter;
	m_ObjectID = objectID;
	m_TemplateID = info.lot;
	m_ParentEntity = parentEntity;
	m_Character = nullptr;
	m_GMLevel = eGameMasterLevel::CIVILIAN;
	m_NetworkID = 0;
	m_Groups = {};
	m_OwnerOverride = LWOOBJID_EMPTY;
	m_Timers = {};
	m_ChildEntities = {};
	m_ScheduleKiller = nullptr;
	m_Components = {};
	m_DieCallbacks = {};
	m_PhantomCollisionCallbacks = {};
	m_IsParentChildDirty = true;

	m_Settings = info.settings;
	m_StoredConfig = info.settings;
	// A child added to the world gets its parent's ID in its stored config; its vars start as a copy of that
	if (parentEntity) {
		m_StoredConfig.Insert<LWOOBJID>(u"parentID", parentEntity->GetObjectID());
		if (!m_Settings.values.contains(u"parentID")) m_Settings.Insert<LWOOBJID>(u"parentID", parentEntity->GetObjectID());
	}
	m_NetworkSettings = info.networkSettings;
	m_DefaultPosition = info.pos;
	m_DefaultRotation = info.rot;
	m_Scale = info.scale;
	m_Scene = info.scene;
	m_IsSceneObject = info.sceneObject;
	m_Spawner = info.spawner;
	m_SpawnerID = info.spawnerID;
	m_HasSpawnerNodeID = info.hasSpawnerNodeID;
	m_SpawnerNodeID = info.spawnerNodeID;
	m_SpawnerObjectID = info.spawner ? info.spawner->m_Info.spawnerID : LWOOBJID_EMPTY;
	m_SpawnerNodeIndex = info.spawnerNodeIndex;

	m_PlayerIsReadyForUpdates = info.lot != 1;

	if (parentUser) {
		m_Character = parentUser->GetLastUsedChar();
		parentUser->SetLoggedInChar(objectID);
		m_GMLevel = m_Character->GetGMLevel();

		m_Character->SetEntity(this);
		if (Game::server) ApplyMatchingConfig(m_Character->TakeMatchingConfig(Game::server->GetZoneID()));

		PlayerManager::AddPlayer(this);
	}
}

Entity::~Entity() {
	if (IsPlayer()) LOG("Deleted player");

	Preshutdown();

	if (m_Character) {
		m_Character->SaveXMLToDatabase();
		m_Character->SetEntity(nullptr);
	}

	CancelAllTimers();
	CancelCallbackTimers();

	// No notification outlives either object: drop the requests this object made, and tell the objects that asked
	// this one for notifications to forget them
	if (Game::entityManager) {
		for (const auto targetID : m_NotificationTargets) {
			if (auto* const target = Game::entityManager->GetEntity(targetID); target && target != this) target->DropNotificationRequestsFrom(m_ObjectID);
		}
		for (const auto& request : m_NotificationRequests) {
			if (auto* const requester = Game::entityManager->GetEntity(request.requester); requester && requester != this) requester->ForgetNotificationTarget(m_ObjectID);
		}
	}
	m_NotificationTargets.clear();
	m_NotificationRequests.clear();

	// The client's Shutdown, for every component in the order they were made, before any is deleted
	for (auto* const component : m_ComponentOrder) component->Shutdown();

	// Deleted in the order they were made; one already deleted reads as absent to the ones still to go
	for (auto* const component : m_ComponentOrder) {
		for (auto& slot : m_Components | std::views::values) if (slot == component) slot = nullptr;
		delete component;
	}
	m_ComponentOrder.clear();
	m_Components.clear();

	for (auto* const child : m_ChildEntities) {
		if (child) child->RemoveParent();
	}

	if (m_ParentEntity) {
		GameMessages::ChildRemoved removedMsg{};
		removedMsg.childID = m_ObjectID;
		removedMsg.target = m_ParentEntity->GetObjectID();
		removedMsg.Send();
		m_ParentEntity->RemoveChild(this);
	}
}

void Entity::Preshutdown() {
	if (m_IsPreshutdown) return;
	m_IsPreshutdown = true;

	if (IsPlayer()) {
		// No longer listed as in the world: what hears them leave does not count them
		if (!PlayerManager::RemovePlayer(this)) LOG("Unable to find player to remove from manager.");
	}

	for (auto* const component : m_ComponentOrder) component->Preshutdown();
}

namespace {
	// The order the client makes an object's components in (ComponentOrderVector::Initialize, walked by
	// ObjectLoader2::DoObjectComponentLoad; crafting 107 only for game versions above 999). Racing stats 74 has an
	// allocator there but is not in the order list read so far; it is made last until its place is known)
	constexpr auto ClientComponentLoadOrder = [] {
		constexpr std::array<uint32_t, 80> types{ 108, 24, 61, 1, 18, 47, 46, 30, 20, 3, 40, 7, 35, 4, 106, 110, 111, 26, 17, 78, 31, 5, 9, 60, 10, 11, 12, 114, 28, 13, 14, 48, 73, 16, 100, 102, 19, 105, 39, 23, 25, 51, 52, 53, 27, 66, 116, 32, 75, 36, 113, 42, 43, 97, 45, 104, 6, 41, 49, 50, 38, 54, 22, 62, 29, 2, 55, 56, 77, 79, 59, 64, 65, 67, 68, 72, 71, 103, 76, 74 };
		std::array<eReplicaComponentType, types.size()> order{};
		for (size_t i = 0; i < types.size(); i++) order[i] = static_cast<eReplicaComponentType>(types[i]);
		return order;
	}();

	// A component the client makes from its registry entry alone (most LWOxComponent::Allocator functions): ids from
	// MinID up make one
	template <typename ComponentType, eReplicaComponentType Type, int32_t MinID>
	void RegistryAllocator(Entity& entity, ObjectLoadState& state) {
		const auto id = state.GetComponentID(Type, -1);
		if (id >= MinID) entity.AddComponent<ComponentType>(id);
	}

	// The allocator for each type DoObjectComponentLoad walks (the client's allocator table); a type with none makes
	// nothing
	const std::unordered_map<eReplicaComponentType, ComponentAllocator> ComponentAllocators{
		{ eReplicaComponentType::POSSESSABLE, &RegistryAllocator<PossessableComponent, eReplicaComponentType::POSSESSABLE, 1> },
		{ eReplicaComponentType::MODULE_ASSEMBLY, &RegistryAllocator<ModuleAssemblyComponent, eReplicaComponentType::MODULE_ASSEMBLY, 1> },
		{ eReplicaComponentType::CONTROLLABLE_PHYSICS, &ControllablePhysicsComponent::Allocator },
		{ eReplicaComponentType::HAVOK_VEHICLE_PHYSICS, &HavokVehiclePhysicsComponent::Allocator },
		{ eReplicaComponentType::RIGID_BODY_PHANTOM_PHYSICS, &RegistryAllocator<RigidbodyPhantomPhysicsComponent, eReplicaComponentType::RIGID_BODY_PHANTOM_PHYSICS, 1> },
		{ eReplicaComponentType::SIMPLE_PHYSICS, &SimplePhysicsComponent::Allocator },
		{ eReplicaComponentType::PHANTOM_PHYSICS, &PhantomPhysicsComponent::Allocator },
		{ eReplicaComponentType::DESTROYABLE, &DestroyableComponent::Allocator },
		{ eReplicaComponentType::MINIFIG, &RegistryAllocator<MinifigComponent, eReplicaComponentType::MINIFIG, 1> },
		{ eReplicaComponentType::CHARACTER, &CharacterComponent::Allocator },
		{ eReplicaComponentType::PET, &PetComponent::Allocator },
		{ eReplicaComponentType::INVENTORY, &InventoryComponent::Allocator },
		{ eReplicaComponentType::PROXIMITY_MONITOR, &RegistryAllocator<ProximityMonitorComponent, eReplicaComponentType::PROXIMITY_MONITOR, 1> },
		{ eReplicaComponentType::MOVEMENT_AI, &MovementAIComponent::Allocator },
		{ eReplicaComponentType::SCRIPT, &ScriptComponent::Allocator },
		{ eReplicaComponentType::SKILL, &SkillComponent::Allocator },
		{ eReplicaComponentType::BASE_COMBAT_AI, &BaseCombatAIComponent::Allocator },
		{ eReplicaComponentType::ITEM, &ItemComponent::Allocator },
		{ eReplicaComponentType::BUILD_BORDER, &RegistryAllocator<BuildBorderComponent, eReplicaComponentType::BUILD_BORDER, 0> },
		{ eReplicaComponentType::QUICK_BUILD, &QuickBuildComponent::Allocator },
		{ eReplicaComponentType::MISSION_OFFER, &RegistryAllocator<MissionOfferComponent, eReplicaComponentType::MISSION_OFFER, 0> },
		{ eReplicaComponentType::VENDOR, &VendorComponent::Allocator },
		{ eReplicaComponentType::DONATION_VENDOR, &DonationVendorComponent::Allocator },
		{ eReplicaComponentType::ACHIEVEMENT_VENDOR, &AchievementVendorComponent::Allocator },
		{ eReplicaComponentType::SHOOTING_GALLERY, &RegistryAllocator<ShootingGalleryComponent, eReplicaComponentType::SHOOTING_GALLERY, 1> },
		{ eReplicaComponentType::SCRIPTED_ACTIVITY, &RegistryAllocator<ScriptedActivityComponent, eReplicaComponentType::SCRIPTED_ACTIVITY, 0> },
		{ eReplicaComponentType::COLLECTIBLE, &CollectibleComponent::Allocator },
		{ eReplicaComponentType::MOVING_PLATFORM, &MovingPlatformComponent::Allocator },
		{ eReplicaComponentType::LUP_EXHIBIT, &RegistryAllocator<LUPExhibitComponent, eReplicaComponentType::LUP_EXHIBIT, 0> },
		{ eReplicaComponentType::PROPERTY, &RegistryAllocator<PropertyComponent, eReplicaComponentType::PROPERTY, 0> },
		{ eReplicaComponentType::MODEL, &ModelComponent::Allocator },
		{ eReplicaComponentType::PROPERTY_ENTRANCE, &RegistryAllocator<PropertyEntranceComponent, eReplicaComponentType::PROPERTY_ENTRANCE, 1> },
		{ eReplicaComponentType::MULTI_ZONE_ENTRANCE, &RegistryAllocator<MultiZoneEntranceComponent, eReplicaComponentType::MULTI_ZONE_ENTRANCE, 0> }, // always id 0
		{ eReplicaComponentType::PROPERTY_MANAGEMENT, &RegistryAllocator<PropertyManagementComponent, eReplicaComponentType::PROPERTY_MANAGEMENT, 0> },
		{ eReplicaComponentType::RAIL_ACTIVATOR, &RegistryAllocator<RailActivatorComponent, eReplicaComponentType::RAIL_ACTIVATOR, 1> },
		{ eReplicaComponentType::BOUNCER, &RegistryAllocator<BouncerComponent, eReplicaComponentType::BOUNCER, 0> }, // every bouncer's id is 0
		{ eReplicaComponentType::SWITCH, &RegistryAllocator<SwitchComponent, eReplicaComponentType::SWITCH, 0> },
		{ eReplicaComponentType::MINI_GAME_CONTROL, &RegistryAllocator<MiniGameControlComponent, eReplicaComponentType::MINI_GAME_CONTROL, 0> }, // the zone control object's id is 0
		{ eReplicaComponentType::RENDER, &RenderComponent::Allocator },
		{ eReplicaComponentType::SOUND_TRIGGER, &SoundTriggerComponent::Allocator },
		{ eReplicaComponentType::PROPERTY_VENDOR, &RegistryAllocator<PropertyVendorComponent, eReplicaComponentType::PROPERTY_VENDOR, 0> },
		{ eReplicaComponentType::ROCKET_LAUNCH, &RegistryAllocator<RocketLaunchpadControlComponent, eReplicaComponentType::ROCKET_LAUNCH, 1> },
		{ eReplicaComponentType::RACING_CONTROL, &RegistryAllocator<RacingControlComponent, eReplicaComponentType::RACING_CONTROL, 1> },
		{ eReplicaComponentType::SOUND_REPEATER, &RegistryAllocator<SoundRepeaterComponent, eReplicaComponentType::SOUND_REPEATER, 0> },
		{ eReplicaComponentType::SOUND_AMBIENT_2D, &RegistryAllocator<SoundAmbient2DComponent, eReplicaComponentType::SOUND_AMBIENT_2D, 0> },
		{ eReplicaComponentType::SOUND_AMBIENT_3D, &RegistryAllocator<SoundAmbient3DComponent, eReplicaComponentType::SOUND_AMBIENT_3D, 0> },
		{ eReplicaComponentType::CULLING_PLANE, &RegistryAllocator<CullingPlaneComponent, eReplicaComponentType::CULLING_PLANE, 0> },
		{ eReplicaComponentType::PLATFORM_BOUNDARY, &RegistryAllocator<PlatformBoundaryComponent, eReplicaComponentType::PLATFORM_BOUNDARY, 0> },
		{ eReplicaComponentType::REBUILD, &RegistryAllocator<ModularBuildComponent, eReplicaComponentType::REBUILD, 0> },
		{ eReplicaComponentType::REBUILD_START, &RegistryAllocator<BuildControllerComponent, eReplicaComponentType::REBUILD_START, 0> },
		{ eReplicaComponentType::REBUILD_ACTIVATOR, &RegistryAllocator<RebuildActivatorComponent, eReplicaComponentType::REBUILD_ACTIVATOR, 0> },
		{ eReplicaComponentType::CHEST, &RegistryAllocator<ChestComponent, eReplicaComponentType::CHEST, 0> },
		{ eReplicaComponentType::BLUEPRINT, &RegistryAllocator<BlueprintComponent, eReplicaComponentType::BLUEPRINT, 0> },
		{ eReplicaComponentType::MODULE, &RegistryAllocator<ModuleComponent, eReplicaComponentType::MODULE, 0> },
		{ eReplicaComponentType::ARCADE, &RegistryAllocator<ArcadeComponent, eReplicaComponentType::ARCADE, 0> },
		{ eReplicaComponentType::MODEL_BUILDER, &RegistryAllocator<ModelBuilderComponent, eReplicaComponentType::MODEL_BUILDER, 0> },
		{ eReplicaComponentType::SPRINGPAD, &RegistryAllocator<SpringpadComponent, eReplicaComponentType::SPRINGPAD, 0> },
		{ eReplicaComponentType::CHANGLING, &RegistryAllocator<ChangelingComponent, eReplicaComponentType::CHANGLING, 0> },
		{ eReplicaComponentType::CHOICE_BUILD, &RegistryAllocator<ChoiceBuildComponent, eReplicaComponentType::CHOICE_BUILD, 0> },
		{ eReplicaComponentType::PACKAGE, &RegistryAllocator<PackageComponent, eReplicaComponentType::PACKAGE, 0> },
		{ eReplicaComponentType::CUSTOM_BUILD_ASSEMBLY, &RegistryAllocator<CustomBuildAssemblyComponent, eReplicaComponentType::CUSTOM_BUILD_ASSEMBLY, 0> },
		{ eReplicaComponentType::SHOWCASE_MODEL_HANDLER, &RegistryAllocator<ShowcaseModelHandlerComponent, eReplicaComponentType::SHOWCASE_MODEL_HANDLER, 0> },
		{ eReplicaComponentType::GENERIC_ACTIVATOR, &RegistryAllocator<GenericActivatorComponent, eReplicaComponentType::GENERIC_ACTIVATOR, 0> },
		{ eReplicaComponentType::PROJECTILE_PHYSICS, &RegistryAllocator<ProjectilePhysicsComponent, eReplicaComponentType::PROJECTILE_PHYSICS, 0> },
		{ eReplicaComponentType::VEHICLE_PHYSICS, &RegistryAllocator<VehiclePhysicsComponent, eReplicaComponentType::VEHICLE_PHYSICS, 0> },
		{ eReplicaComponentType::PHYSICS_SYSTEM, &PhysicsSystemComponent::Allocator },
		{ eReplicaComponentType::SPAWNER, &RegistryAllocator<SpawnerComponent, eReplicaComponentType::SPAWNER, 0> },
		{ eReplicaComponentType::HF_LIGHT_DIRECTION_GADGET, &RegistryAllocator<HFLightDirectionGadgetComponent, eReplicaComponentType::HF_LIGHT_DIRECTION_GADGET, 0> },
		{ eReplicaComponentType::PLAYER_FORCED_MOVEMENT, &PlayerForcedMovementComponent::Allocator },
		{ eReplicaComponentType::EXHIBIT, &RegistryAllocator<ExhibitComponent, eReplicaComponentType::EXHIBIT, 0> }, // 1.10.64 makes nothing here (showcases were cut); it sends nothing, so unchanged clients are unaffected
		{ eReplicaComponentType::BBB, &BBBComponent::Allocator },
		{ eReplicaComponentType::ROCKET_LANDING, &RegistryAllocator<RocketLandingComponent, eReplicaComponentType::ROCKET_LANDING, 0> },
		{ eReplicaComponentType::FACTION_TRIGGER, &RegistryAllocator<FactionTriggerComponent, eReplicaComponentType::FACTION_TRIGGER, 0> },
		{ eReplicaComponentType::GATE_RUSH_CONTROL, &RegistryAllocator<GateRushComponent, eReplicaComponentType::GATE_RUSH_CONTROL, 0> },
		{ eReplicaComponentType::ROLLER, &RegistryAllocator<RollerComponent, eReplicaComponentType::ROLLER, 0> },
		{ eReplicaComponentType::PROPERTY_PLAQUE, &RegistryAllocator<PropertyPlaqueComponent, eReplicaComponentType::PROPERTY_PLAQUE, 0> },
		{ eReplicaComponentType::RACING_STATS, &RegistryAllocator<RacingStatsComponent, eReplicaComponentType::RACING_STATS, 0> },
		{ eReplicaComponentType::CRAFTING, &RegistryAllocator<CraftingComponent, eReplicaComponentType::CRAFTING, 0> },
	};
}

int32_t ObjectLoadState::GetComponentID(const eReplicaComponentType type, const int32_t defaultValue) const {
	if (whitelist && std::ranges::find(*whitelist, type) == whitelist->end()) return defaultValue;
	return CDClientManager::GetTable<CDComponentsRegistryTable>()->GetByIDAndType(lot, type, defaultValue);
}

// ObjectLoader2::DoObjectPreLoad: what the object's components will be before any is made
ObjectLoadState Entity::DoObjectPreLoad() {
	ObjectLoadState state;
	state.lot = m_TemplateID;

	// The player's own components (HandleLocalPlayer makes them for the local player, not from the registry)
	if (m_Character && m_Character->GetParentUser()) {
		// The flags first: the missions' flag tasks count them as the missions load
		AddComponent<FlagComponent>(-1);
		AddComponent<MissionComponent>(-1);
		AddComponent<FactionTriggerComponent>(-1);
		AddComponent<PlayerPetTamingComponent>(-1);
		AddComponent<PropertyEditorComponent>(-1);
		AddComponent<TeamsComponent>(-1);
		AddComponent<PetControlComponent>(-1);
		AddComponent<TradeComponent>(-1);
	}

	// markedAsPhantom doesn't count when the registry has phantom physics
	state.markedAsPhantom = HasVar(u"markedAsPhantom") && state.GetComponentID(eReplicaComponentType::PHANTOM_PHYSICS, -1) == -1;

	// A model with behaviors (not inInventory, and modelType and modelBehaviors in its config) gets its
	// physics from the model case, which takes the registry's simple physics id
	state.hasModelBehaviors = !GetVar<bool>(u"inInventory") && HasVar(u"modelType") && HasVar(u"modelBehaviors");

	// ApplyMovementAiIfNeeded: an object with a script (its registry's, or a custom script in the config,
	// ApplyScriptComponentIfHasScript) or an attached path gets movement AI. Not a spawner object: the client never
	// loads one, the server keeps thousands
	const bool hasScript = state.GetComponentID(eReplicaComponentType::SCRIPT, -1) > -1 || HasVar(u"custom_script_server") || HasVar(u"custom_script_client");
	state.addsMovementAI = m_TemplateID != 176 && (hasScript || HasVar(u"attached_path"));

	// ObjectLoader2::ApplyComponentWhitelist: the config's componentWhitelist keeps only these registry
	// components (the lists ObjectLoader2's constructor builds; property models use 1)
	static constexpr std::array<std::initializer_list<eReplicaComponentType>, 5> COMPONENT_WHITELISTS{ {
		{ eReplicaComponentType::CONTROLLABLE_PHYSICS, eReplicaComponentType::SIMPLE_PHYSICS, eReplicaComponentType::RENDER },
		{ eReplicaComponentType::RENDER, eReplicaComponentType::DESTROYABLE, eReplicaComponentType::ITEM, eReplicaComponentType::BLUEPRINT,
		  eReplicaComponentType::MODEL, eReplicaComponentType::CONTROLLABLE_PHYSICS, eReplicaComponentType::SIMPLE_PHYSICS, eReplicaComponentType::SPAWNER },
		{ eReplicaComponentType::RENDER, eReplicaComponentType::ITEM, eReplicaComponentType::BLUEPRINT },
		{ eReplicaComponentType::PET, eReplicaComponentType::SKILL, eReplicaComponentType::DESTROYABLE, eReplicaComponentType::RENDER, eReplicaComponentType::CONTROLLABLE_PHYSICS },
		{ eReplicaComponentType::CONTROLLABLE_PHYSICS, eReplicaComponentType::SIMPLE_PHYSICS, eReplicaComponentType::RENDER },
	} };
	const auto whitelistIndex = HasVar(u"componentWhitelist") ? GetVarAs<int32_t>(u"componentWhitelist") : -1;
	state.whitelist =
		whitelistIndex >= 0 && whitelistIndex < static_cast<int32_t>(COMPONENT_WHITELISTS.size()) ? &COMPONENT_WHITELISTS[whitelistIndex] : nullptr;

	return state;
}

// ObjectLoader2::DoObjectComponentLoad: the components in the client's order, then the ones it adds after
void ObjectLoadState::AddProximityAndPathfinding(Entity& entity) {
	if (!entity.HasComponent(eReplicaComponentType::PROXIMITY_MONITOR)) entity.AddComponent<ProximityMonitorComponent>(-1);
	const bool hasMovementPhysics = entity.HasComponent(eReplicaComponentType::CONTROLLABLE_PHYSICS) || entity.HasComponent(eReplicaComponentType::PROJECTILE_PHYSICS)
		|| entity.HasComponent(eReplicaComponentType::VEHICLE_PHYSICS) || entity.HasComponent(eReplicaComponentType::HAVOK_VEHICLE_PHYSICS);
	if (hasMovementPhysics && !entity.HasComponent(eReplicaComponentType::PATHFINDING)) entity.AddComponent<PathfindingComponent>(-1);
}

void Entity::DoObjectComponentLoad(ObjectLoadState& state) {
	/**
	 * The components in the client's load order (ObjectLoader2::DoObjectComponentLoad walks
	 * ComponentOrderVector::Initialize's list), each by its type's allocator: a component that looks at
	 * another one finds it made when the client's does. Ids a component needs from a later one come from the registry.
	 */
	const auto allocate = [this, &state](const eReplicaComponentType type) {
		if (state.whitelist && std::ranges::find(*state.whitelist, type) == state.whitelist->end()) return;
		const auto allocator = ComponentAllocators.find(type);
		if (allocator != ComponentAllocators.end()) allocator->second(*this, state);
	};
	for (const auto type : ClientComponentLoadOrder) allocate(type);
	// Crafting last, only for game versions above 999
	if (CraftingComponent::IsMade()) allocate(eReplicaComponentType::CRAFTING);

	/**
	 * Added after the walk, as the client does (DoObjectComponentLoad): the ghost of a character (LWOGhostComponent's
	 * allocator makes one for characters with physics; level and plain spawned objects get none), then the
	 * trigger from the level config
	 */
	// LWODestroyableComponent::Allocator: a smashable object (is_smashable) without one gets a destroyable
	if (!HasComponent(eReplicaComponentType::DESTROYABLE) && m_TemplateID != 176 && GetVarAs<int32_t>(u"is_smashable") != 0) {
		AddComponent<DestroyableComponent>(-1);
	}
	if (m_Character && HasComponent(eReplicaComponentType::CONTROLLABLE_PHYSICS)) {
		AddComponent<GhostComponent>(-1);
	}
	// A mission offer's object gets a proximity monitor after the walk when it has none (the registry's mission offer;
	// a character's is DLU's own)
	if (!m_Character && HasComponent(eReplicaComponentType::MISSION_OFFER) && !HasComponent(eReplicaComponentType::PROXIMITY_MONITOR)) {
		AddComponent<ProximityMonitorComponent>(-1);
	}
	const auto triggerInfo = GetVarAsString(u"trigger_id");
	if (!triggerInfo.empty()) AddComponent<TriggerComponent>(-1, triggerInfo);
}

void Entity::LoadTemplateData() {
	const auto& object = CDClientManager::GetTable<CDObjectsTable>()->GetByID(m_TemplateID);
	if (object.id == m_TemplateID && object.interactionDistance >= 0.0f) m_InteractionDistance = object.interactionDistance;
}

// The client erases interaction_distance from the config once read; server scripts still read it, so it stays
void Entity::ScheduleScriptStartup() {
	// Hacky way to trigger these when the object has had a chance to get constructed
	m_ScriptStartupPending = true;
	AddCallbackTimer(0, [this]() {
		m_ScriptStartupPending = false;
		this->GetScript()->OnStartup(this);
		// A copy: a script reacting to it may add components
		const auto components = this->m_ComponentOrder;
		for (auto* const component : components) {
			if (auto* const physics = dynamic_cast<PhysicsComponent*>(component)) physics->OnPhysicsReady();
		}
		if (this->m_ParentEntity) {
			GameMessages::ChildLoaded childLoaded;
			childLoaded.childID = this->m_ObjectID;
			childLoaded.templateID = this->GetLOT();
			this->m_ParentEntity->OnChildLoaded(childLoaded);
		}
		});
}

void Entity::LoadConfigData() {
	if (HasVar(u"interaction_distance")) m_InteractionDistance = GetVarAs<float>(u"interaction_distance");
	if (HasVar(u"objectWorldState")) m_ObjectWorldState = GetVarAs<int32_t>(u"objectWorldState");
	if (HasVar(u"CheckPrecondition")) m_CheckPrecondition = GetVar<std::u16string>(u"CheckPrecondition");
}

void Entity::Initialize() {
	RegisterMsg(&Entity::MsgRequestServerObjectInfo);
	RegisterMsg(&Entity::MsgUse);
	RegisterMsg(&Entity::MsgReportOffensiveModel);
	RegisterMsg(&Entity::MsgReportOffensiveProperty);
	RegisterMsg(&Entity::MsgModularBuildMoveAndEquip);
	RegisterMsg(&Entity::MsgModularBuildConvertModel);
	RegisterMsg(&Entity::MsgUnUseBBBModel);
	RegisterMsg(&Entity::MsgChildRemoved);
	RegisterMsg(&Entity::MsgGetSpawnedObjectSpawnerInfo);
	RegisterMsg(&Entity::MsgFireEventServerSide);
	RegisterMsg(&Entity::MsgGetObjectsInGroup);
	RegisterMsg(&Entity::MsgSetProximityRadius);
	RegisterMsg(&Entity::MsgGetName);
	RegisterMsg(&Entity::MsgSetRotation);
	RegisterMsg(&Entity::MsgIsCharacter);
	RegisterMsg(&Entity::MsgGetType);
	RegisterMsg(&Entity::MsgGetVersioningInfo);
	RegisterMsg(&Entity::MsgGetParentObj);
	RegisterMsg(&Entity::MsgCheckListOfPreconditionsFromLua);
	RegisterMsg(&Entity::MsgCheckPrecondition);
	RegisterMsg(&Entity::MsgAddObjectToGroup);
	RegisterMsg(&Entity::MsgGetItemOwner);
	RegisterMsg(&Entity::MsgGetInteractionDistance);
	RegisterMsg(&Entity::MsgHasComponentType);
	RegisterMsg(&Entity::MsgCreatePositionString);
	RegisterMsg(&Entity::MsgGetCurrentSpeed);
	RegisterMsg(&Entity::MsgGetGMLevel);
	RegisterMsg(&Entity::MsgGetLinearVelocity);
	RegisterMsg(&Entity::MsgRemoveObjectFromGroup);
	RegisterMsg(&Entity::MsgFaceTarget);
	/**
	 * Setup groups
	 */

	const auto groupIDs = GetVarAsString(u"groupID");

	if (!groupIDs.empty()) {
		m_Groups = GeneralUtils::SplitString(groupIDs, ';');
		if (!m_Groups.empty()) {
			if (m_Groups.back().empty()) m_Groups.erase(m_Groups.end() - 1);
		}
	}

	/**
	 * Set ourselves as a child of our parent
	 */

	if (m_ParentEntity != nullptr) {
		m_ParentEntity->AddChild(this);
	}

	LoadTemplateData();

	const auto firstLoaded = m_ComponentOrder.size();
	m_LoadingComponents = true;
	auto loadState = DoObjectPreLoad();
	DoObjectComponentLoad(loadState);
	m_LoadingComponents = false;
	// The components the load made (a component added while one of them loads its config loads at once instead)
	const auto endLoaded = m_ComponentOrder.size();

	// LWOGameObject::MakeReadyForSerialization: every component exists; the object loads its config, then
	// each component the config and a character's save, in the order they were made
	LoadConfigData();
	for (auto i = firstLoaded; i < endLoaded; i++) {
		m_ComponentOrder[i]->LoadConfigData();
		if (m_Character) m_ComponentOrder[i]->LoadFromSaveData(m_Character->GetXMLDoc());
	}

	// Every component exists: the client's Startup step
	for (auto i = firstLoaded; i < endLoaded; i++) m_ComponentOrder[i]->Startup();
	m_ComponentsStarted = true;

	ScheduleScriptStartup();

	if (!m_Character && Game::entityManager->GetGhostingEnabled()) {
		// Don't ghost what is likely large scene elements
		if (HasComponent(eReplicaComponentType::SIMPLE_PHYSICS) && HasComponent(eReplicaComponentType::RENDER) && (m_Components.size() == 2 || (HasComponent(eReplicaComponentType::TRIGGER) && m_Components.size() == 3))) {
			goto no_ghosting;
		}

		/* Filter for ghosting candidates.
		 *
		 * Don't ghost moving platforms, until we've got proper syncing for those.
		 * Don't ghost big phantom physics triggers, as putting those to sleep might prevent interactions.
		 * Don't ghost property related objects, as the client expects those to always be loaded.
		 */
		if (
			!EntityManager::IsExcludedFromGhosting(GetLOT()) &&
			!HasComponent(eReplicaComponentType::SCRIPTED_ACTIVITY) &&
			!HasComponent(eReplicaComponentType::MOVING_PLATFORM) &&
			!HasComponent(eReplicaComponentType::PHANTOM_PHYSICS) &&
			!HasComponent(eReplicaComponentType::PROPERTY) &&
			!HasComponent(eReplicaComponentType::RACING_CONTROL) &&
			!HasComponent(eReplicaComponentType::GATE_RUSH_CONTROL) &&
			!HasComponent(eReplicaComponentType::HAVOK_VEHICLE_PHYSICS)
			)
			//if (HasComponent(eReplicaComponentType::BASE_COMBAT_AI))
		{
			m_IsGhostingCandidate = true;
		}

		if (GetLOT() == 6368) {
			m_IsGhostingCandidate = true;
		}

		// Special case for collectibles in Ninjago
		if (HasComponent(eReplicaComponentType::COLLECTIBLE) && Game::server->GetZoneID() == 2000) {
			m_IsGhostingCandidate = true;
		}
	}

no_ghosting:

	TriggerEvent(eTriggerEventType::CREATE, this);

	if (m_Character) {
		auto* controllablePhysicsComponent = GetComponent<ControllablePhysicsComponent>();
		auto* levelComponent = GetComponent<LevelProgressionComponent>();

		if (controllablePhysicsComponent && levelComponent) {
			controllablePhysicsComponent->SetSpeedMultiplier(levelComponent->GetSpeedBase() / 500.0f);
		}
	}
}

void Entity::OnEnterScope(Entity& player) {
	for (size_t i = 0; i < m_ComponentOrder.size(); i++) m_ComponentOrder[i]->OnEnterScope(player);
}

void Entity::OnLeaveScope(Entity& player) {
	for (size_t i = 0; i < m_ComponentOrder.size(); i++) m_ComponentOrder[i]->OnLeaveScope(player);
}

bool Entity::operator==(const Entity& other) const {
	return other.m_ObjectID == m_ObjectID;
}

bool Entity::operator!=(const Entity& other) const {
	return !operator==(other);
}

Component* Entity::GetComponent(eReplicaComponentType componentID) const {
	const auto& index = m_Components.find(componentID);
	return index != m_Components.end() ? index->second : nullptr;
}

bool Entity::HasComponent(const eReplicaComponentType componentId) const {
	return m_Components.contains(componentId);
}

void Entity::Subscribe(LWOOBJID scriptObjId, CppScripts::Script* scriptToAdd, const std::string& notificationName) {
	if (notificationName == "HitOrHealResult" || notificationName == "Hit") {
		auto* const  destroyableComponent = GetComponent<DestroyableComponent>();
		if (!destroyableComponent) return;
		destroyableComponent->Subscribe(scriptObjId, scriptToAdd);
	} else if (notificationName == "PlayerResurrectionFinished") {
		LOG("Subscribing to PlayerResurrectionFinished");
		m_Subscriptions[scriptObjId][notificationName] = scriptToAdd;
	} else if (notificationName == "FireEvent" || notificationName == "CelebrationCompleted" || notificationName == "PlayerRailArrivedNotification") {
		m_Subscriptions[scriptObjId][notificationName] = scriptToAdd;
	}
}

void Entity::Unsubscribe(LWOOBJID scriptObjId, const std::string& notificationName) {
	if (notificationName == "HitOrHealResult" || notificationName == "Hit") {
		auto* const  destroyableComponent = GetComponent<DestroyableComponent>();
		if (!destroyableComponent) return;
		destroyableComponent->Unsubscribe(scriptObjId);
	} else if (notificationName == "PlayerResurrectionFinished") {
		LOG("Unsubscribing from PlayerResurrectionFinished");
		m_Subscriptions[scriptObjId].erase(notificationName);
	} else if (notificationName == "FireEvent" || notificationName == "CelebrationCompleted" || notificationName == "PlayerRailArrivedNotification") {
		m_Subscriptions[scriptObjId].erase(notificationName);
	}
}

void Entity::SetProximityRadius(float proxRadius, std::string name, uint32_t collisionGroup) {
	auto* proxMon = GetComponent<ProximityMonitorComponent>();
	if (!proxMon) proxMon = AddComponent<ProximityMonitorComponent>(-1);
	proxMon->SetProximityRadius(proxRadius, name, collisionGroup);
}

void Entity::SetProximityRadius(dpEntity* entity, std::string name) {
	auto* proxMon = GetComponent<ProximityMonitorComponent>();
	if (!proxMon) proxMon = AddComponent<ProximityMonitorComponent>(-1);
	proxMon->SetProximityRadius(entity, name);
}

void Entity::SetGMLevel(eGameMasterLevel value) {
	m_GMLevel = value;
	if (m_Character) m_Character->SetGMLevel(value);

	auto* const characterComponent = GetComponent<CharacterComponent>();
	if (!characterComponent) return;

	characterComponent->SetGMLevel(value);

	GameMessages::SetGMLevel setGMLevel;
	setGMLevel.target = m_ObjectID;
	setGMLevel.level = value;
	setGMLevel.Send(UNASSIGNED_SYSTEM_ADDRESS);

	// Update the chat server of our GM Level
	{
		ChatPackets::GMLevelUpdate update;
		update.playerID = m_ObjectID;
		update.gmLevel = m_GMLevel;
		ChatServerLink::Send(update);
	}
}

bool Entity::IsVarSentToClient(const std::u16string& name) const {
	if (GetComponent<ModelComponent>() && !GetComponent<PetComponent>()) return m_Settings.values.contains(name);
	const auto& syncLDF = GetVar<std::vector<std::u16string>>(u"syncLDF");
	return std::ranges::find(syncLDF, name) != syncLDF.end();
}

bool Entity::IsVarKnownToClient(const std::u16string& name) const {
	if (IsVarSentToClient(name)) return true;
	// A spawner placed in the zone's scenes: the client finds its config (spawners from paths or scripts have no scene)
	return m_SpawnerID != 0 && m_Scene >= 0 && HasVar(name);
}

void Entity::WriteLDFData(const LwoNameValue& ldf, RakNet::BitStream& outBitStream) const {
	RakNet::BitStream settingStream;
	int32_t numberOfValidKeys = ldf.values.size();

	// Writing keys value pairs the client does not expect to receive or interpret will result in undefined behavior,
	// so we need to filter out any keys that are not valid and fix the number of valid keys to be correct.
	for (const auto& data : ldf.values | std::views::values) {
		if (data && data->GetValueType() != eLDFType::LDF_TYPE_UNKNOWN) {
			data->WriteToPacket(settingStream);
		} else {
			numberOfValidKeys--;
		}
	}

	// Now write it to the main bitstream
	outBitStream.Write<uint32_t>(settingStream.GetNumberOfBytesUsed() + 1 + sizeof(uint32_t));
	outBitStream.Write<uint8_t>(0); //no compression used
	outBitStream.Write(numberOfValidKeys);
	outBitStream.Write(settingStream);
}

void Entity::WriteBaseReplicaData(RakNet::BitStream& outBitStream, eReplicaPacketType packetType) {
	if (packetType == eReplicaPacketType::CONSTRUCTION) {
		outBitStream.Write(m_ObjectID);
		outBitStream.Write(m_TemplateID);

		const auto& name = GeneralUtils::ASCIIToUTF16(IsPlayer() ?
			m_Character ? m_Character->GetName() : "Invalid"
			: GetVar<std::string>(u"npcName"));

		outBitStream.Write<uint8_t>(name.size());
		outBitStream.Write(name);

		// Live sent the object's age on this server in milliseconds: 0 for an object constructed as it is created
		// (a player's own construction on load), the time since load for zone objects.
		outBitStream.Write<uint32_t>(GetTimeSinceCreatedMs());

		const auto& syncLDF = GetVar<std::vector<std::u16string>>(u"syncLDF");

		// Only sync for models.
		if (!m_Settings.values.empty() && (GetComponent<ModelComponent>() && !GetComponent<PetComponent>())) {
			outBitStream.Write1(); // Has ldf data
			WriteLDFData(m_Settings, outBitStream);
		} else if (!syncLDF.empty()) {
			// Find all the ldf data we need to write
			LwoNameValue ldfData;

			for (const auto& data : syncLDF) {
				const auto* toInsert = GetVarData(data);
				if (toInsert) ldfData.values.insert_or_assign(data, toInsert->Copy());
			}

			outBitStream.Write1(); // Has ldf data
			WriteLDFData(ldfData, outBitStream);
		} else {
			outBitStream.Write0(); // No ldf data
		}

		const auto* const triggerComponent = GetComponent<TriggerComponent>();
		if (triggerComponent) {
			// Has trigger component, check to see if we have events to handle
			auto* trigger = triggerComponent->GetTrigger();
			outBitStream.Write<bool>(trigger && !trigger->events.empty());
		} else { // No trigger componenet, so definitely no triggers
			outBitStream.Write0();
		}

		const bool hasParent = m_ParentEntity != nullptr || m_SpawnerID != 0;
		outBitStream.Write(hasParent);
		if (hasParent) {
			// 触るな！
			if (m_ParentEntity != nullptr) outBitStream.Write(GeneralUtils::SetBit(m_ParentEntity->GetObjectID(), static_cast<uint32_t>(eObjectBits::CLIENT)));
			else if (m_Spawner != nullptr && m_Spawner->m_Info.isNetwork) outBitStream.Write(m_SpawnerID);
			else outBitStream.Write(GeneralUtils::SetBit(m_SpawnerID, static_cast<uint32_t>(eObjectBits::CLIENT)));
		}

		outBitStream.Write(m_HasSpawnerNodeID);
		if (m_HasSpawnerNodeID) outBitStream.Write(m_SpawnerNodeID);

		// This zero check should not be here?
		const bool hasDefaultScale = m_Scale != 1.0f && m_Scale != 0.0f;
		outBitStream.Write(hasDefaultScale);
		if (hasDefaultScale) outBitStream.Write(m_Scale);

		outBitStream.Write0(); //ObjectWorldState

		const bool hasGMLevel = m_GMLevel != eGameMasterLevel::CIVILIAN;
		outBitStream.Write(hasGMLevel);
		if (hasGMLevel) outBitStream.Write(m_GMLevel);
	}

	// Only serialize parent / child info should the info be dirty (changed) or if this is the construction of the entity.
	const bool writeParentChild = m_IsParentChildDirty || packetType == eReplicaPacketType::CONSTRUCTION;
	outBitStream.Write(writeParentChild);
	if (writeParentChild) {
		m_IsParentChildDirty = false;
		outBitStream.Write(m_ParentEntity != nullptr);
		if (m_ParentEntity) {
			outBitStream.Write(m_ParentEntity->GetObjectID());
			outBitStream.Write(m_UpdatesWithParentPosition);
		}
		outBitStream.Write(!m_ChildEntities.empty());
		if (!m_ChildEntities.empty()) {
			outBitStream.Write<uint16_t>(std::ranges::count_if(m_ChildEntities, [](const Entity* child) { return child != nullptr; }));
			for (const auto* const child : m_ChildEntities) {
				if (child) outBitStream.Write<LWOOBJID>(child->GetObjectID());
			}
		}
	}
}

namespace {
	/**
	 * The order the client reads components in: LWOGameObject::Deserialize calls each component's Deserialize in the
	 * order of the object's component list, which ObjectLoader2::DoObjectComponentLoad fills in the order of
	 * ObjectLoader2::FillComponentOrder. This is that list, with the components the server writes. CHARACTER is
	 * preceded by POSSESSOR, LEVEL_PROGRESSION and PLAYER_FORCED_MOVEMENT, which WriteComponents writes with it; BUFF
	 * travels with DESTROYABLE.
	 */
	constexpr auto SERIALIZATION_ORDER = [] {
		using enum eReplicaComponentType;
		return std::array{
			POSSESSABLE, MODULE_ASSEMBLY, CONTROLLABLE_PHYSICS, PROJECTILE_PHYSICS, PHYSICS_SYSTEM, HAVOK_VEHICLE_PHYSICS, RIGID_BODY_PHANTOM_PHYSICS, SIMPLE_PHYSICS,
			PHANTOM_PHYSICS, BUFF, DESTROYABLE, CHARACTER, PLAYER_FORCED_MOVEMENT, PET, INVENTORY, SCRIPT, SKILL, BASE_COMBAT_AI, ITEM,
			QUICK_BUILD, VENDOR, DONATION_VENDOR, ACHIEVEMENT_VENDOR, SHOOTING_GALLERY, ROLLER, SCRIPTED_ACTIVITY, COLLECTIBLE,
			MOVING_PLATFORM, CHOICE_BUILD, LUP_EXHIBIT, MODEL, BOUNCER, SWITCH, MINI_GAME_CONTROL, CHEST, RENDER, SOUND_TRIGGER,
			RACING_SOUND_TRIGGER, RACING_CONTROL, GATE_RUSH_CONTROL, BBB,
		};
	}();

	// The component in SERIALIZATION_ORDER the destroyable is written in front of (DESTROYABLE: at its own place,
	// INVALID: after all of them)
	eReplicaComponentType DestroyableSerializationSlot(const Entity& entity) {
		using enum eReplicaComponentType;
		// A DESTROYABLE registry entry puts the destroyable (with the buff in front of it) at its own place. The client
		// makes collectibles and quick builds without one theirs right before themselves.
		if (entity.HasComponent(BUFF)) return DESTROYABLE;
		if (entity.HasComponent(COLLECTIBLE)) return COLLECTIBLE;
		if (entity.HasComponent(QUICK_BUILD)) return QUICK_BUILD;
		// Anything else that has one (is_smashable objects, models) writes it after the others
		return INVALID;
	}
}

void Entity::WriteComponents(RakNet::BitStream& outBitStream, eReplicaPacketType packetType) const {
	const bool bIsInitialUpdate = packetType == eReplicaPacketType::CONSTRUCTION;
	auto* const destroyableComponent = GetComponent<DestroyableComponent>();
	const auto destroyableSlot = DestroyableSerializationSlot(*this);

	using enum eReplicaComponentType;
	for (const auto type : SERIALIZATION_ORDER) {
		if (type == destroyableSlot && destroyableComponent) destroyableComponent->Serialize(outBitStream, bIsInitialUpdate);
		if (type == DESTROYABLE) continue;

		auto* const component = GetComponent(type);
		if (!component) continue;
		// A character writes its forced movement with its other parts (below); an object without one (the registry
		// gives it, LOT 16684) writes it on its own, where the client reads it
		if (type == PLAYER_FORCED_MOVEMENT && HasComponent(CHARACTER)) continue;

		if (type == CHARACTER) {
			// Written with the character component; every character has them, a 0 bit stands in should one be missing
			for (const auto characterPart : { POSSESSOR, LEVEL_PROGRESSION, PLAYER_FORCED_MOVEMENT }) {
				auto* const part = GetComponent(characterPart);
				if (part) part->Serialize(outBitStream, bIsInitialUpdate);
				else outBitStream.Write0();
			}
		}
		component->Serialize(outBitStream, bIsInitialUpdate);
	}
	if (destroyableSlot == INVALID && destroyableComponent) destroyableComponent->Serialize(outBitStream, bIsInitialUpdate);

	// The client makes the trigger component of an object whose header sets the trigger bit after the others, so it is
	// read last. LWOTriggerComponent::Deserialize: a flag and the pick type; live constructions carried
	// the flag and -1 (no pick type).
	const auto* const triggerComponent = GetComponent<TriggerComponent>();
	const auto* const trigger = triggerComponent ? triggerComponent->GetTrigger() : nullptr;
	if (trigger && !trigger->events.empty()) {
		outBitStream.Write(bIsInitialUpdate);
		if (bIsInitialUpdate) outBitStream.Write<int32_t>(-1);
	}
}

void Entity::UpdateXMLDoc(tinyxml2::XMLDocument& doc) {
	//This function should only ever be called from within Character, meaning doc should always exist when this is called.
	//Naturally, we don't include any non-player components in this update function.

	for (auto* const component : m_ComponentOrder) component->WriteSaveData(doc);
}

void Entity::Update(const float deltaTime) {
	uint32_t timerPosition;
	for (timerPosition = 0; timerPosition < m_Timers.size();) {
		auto& timer = m_Timers[timerPosition];
		timer.Update(deltaTime);
		// If the timer is expired, erase it and dont increment the position because the next timer will be at the same position.
		// Before: [0, 1, 2, 3, ..., n]
		// timerPosition  ^
		// After:  [0, 1, 3, ..., n]
		// timerPosition  ^
		if (timer.GetTime() <= 0) {
			// Remove the timer from the list of timers first so that scripts and events can remove timers without causing iterator invalidation
			auto timerName = timer.GetName();
			m_Timers.erase(m_Timers.begin() + timerPosition);
			Profiler::Scope profile("Script timer", Profiler::Phase::SCRIPTS);
			GameMessages::TimerDone timerDone;
			timerDone.name = timerName;
			HandleMsg(timerDone);
		} else {
			// If the timer isnt expired, go to the next timer.
			timerPosition++;
		}
	}

	for (timerPosition = 0; timerPosition < m_CallbackTimers.size(); ) {
		// If the timer is expired, erase it and dont increment the position because the next timer will be at the same position.
		// Before: [0, 1, 2, 3, ..., n]
		// timerPosition  ^
		// After:  [0, 1, 3, ..., n]
		// timerPosition  ^
		auto& callbackTimer = m_CallbackTimers[timerPosition];
		callbackTimer.Update(deltaTime);
		if (callbackTimer.GetTime() <= 0) {
			// Remove the timer from the list of timers first so that callbacks can remove timers without causing iterator invalidation
			auto callback = callbackTimer.GetCallback();
			m_CallbackTimers.erase(m_CallbackTimers.begin() + timerPosition);
			callback();
		} else {
			timerPosition++;
		}
	}

	// Add pending timers to the list of timers so they start next tick.
	if (!m_PendingTimers.empty()) {
		m_Timers.reserve(m_Timers.size() + m_PendingTimers.size());
		m_Timers.insert(m_Timers.end(), m_PendingTimers.begin(), m_PendingTimers.end());
		m_PendingTimers.clear();
	}

	if (!m_PendingCallbackTimers.empty()) {
		m_CallbackTimers.reserve(m_CallbackTimers.size() + m_PendingCallbackTimers.size());
		m_CallbackTimers.insert(m_CallbackTimers.end(), m_PendingCallbackTimers.begin(), m_PendingCallbackTimers.end());
		m_PendingCallbackTimers.clear();
	}

	if (IsSleeping()) {
		if (!m_IsSleeping) {
			Sleep();
			m_IsSleeping = true;
		}

		return;
	} else {
		if (m_IsSleeping) {
			m_IsSleeping = false;
			Wake();
		}
	}


	GetScript()->OnUpdate(this);

	// LWOGameObject::runComponents: in the order the components were made (by index: a Run may add a component)
	for (size_t i = 0; i < m_ComponentOrder.size(); i++) m_ComponentOrder[i]->Run(deltaTime);

	if (m_ShouldDestroyAfterUpdate) {
		Game::entityManager->DestroyEntity(this->GetObjectID());
	}
}

void Entity::OnCollisionProximity(LWOOBJID otherEntity, const std::string& proxName, const std::string& status) {
	Entity* const other = Game::entityManager->GetEntity(otherEntity);
	if (!other) return;

	GameMessages::ProximityUpdate proximityUpdate;
	proximityUpdate.other = other;
	proximityUpdate.name = proxName;
	proximityUpdate.status = status;
	proximityUpdate.objType = CDClientManager::GetTable<CDObjectsTable>()->GetByID(m_TemplateID).type;
	HandleMsg(proximityUpdate);
}

void Entity::OnCollisionPhantom(const LWOOBJID otherEntity) {
	auto* other = Game::entityManager->GetEntity(otherEntity);
	if (!other) return;

	GameMessages::CollisionPhantom collision;
	collision.other = other;
	HandleMsg(collision);

	for (const auto& callback : m_PhantomCollisionCallbacks) {
		callback(other);
	}
}

void Entity::OnCollisionLeavePhantom(const LWOOBJID otherEntity) {
	auto* const other = Game::entityManager->GetEntity(otherEntity);
	if (!other) return;

	GameMessages::OffCollisionPhantom offCollision;
	offCollision.other = other;
	HandleMsg(offCollision);
}

void Entity::OnZoneLoadedInfo(const GameMessages::ZoneLoadedInfo& info) {
	auto zoneLoadedInfo = info;
	HandleMsg(zoneLoadedInfo);
}

void Entity::OnFireEventServerSide(Entity* sender, std::string args, int32_t param1, int32_t param2, int32_t param3, bool fromClient) {
	// The script hears of it as a server send naming the object that fired it
	GameMessages::NetGameMsgEvent<GameMessages::FireEventServerSide> fireEvent;
	fireEvent.msg.target = m_ObjectID;
	fireEvent.msg.args = GeneralUtils::UTF8ToUTF16(args);
	fireEvent.msg.param1 = param1;
	fireEvent.msg.param2 = param2;
	fireEvent.msg.param3 = param3;
	fireEvent.msg.senderID = sender ? sender->GetObjectID() : LWOOBJID_EMPTY;
	fireEvent.target = m_ObjectID;
	fireEvent.sender = sender;
	ScriptComponent::Forward(*this, fireEvent);
	// The components hear a server's FireEvent (the trigger's CUSTOM_EVENT); a client's is the script's alone
	if (!fromClient) HandleMsg(fireEvent);
	// The scripts that asked to hear of this object's FireEvents (a Lua notification request); a copy, as one may cancel
	const auto subscriptions = m_Subscriptions;
	for (const auto& [subscriberID, scripts] : subscriptions) {
		const auto it = scripts.find("FireEvent");
		if (it == scripts.end()) continue;
		auto* const subscriber = Game::entityManager->GetEntity(subscriberID);
		if (subscriber) it->second->NotifyFireEvent(subscriber, this, args);
	}
}

void Entity::NotifyObject(Entity* sender, const std::string& name, int32_t param1, int32_t param2) {
	GameMessages::NotifyObject notify(GetObjectID(), sender->GetObjectID(), GeneralUtils::ASCIIToUTF16(name));
	notify.Send(UNASSIGNED_SYSTEM_ADDRESS);

	// The script hears of it as a server send naming the object that notified it
	GameMessages::NetGameMsgEvent<GameMessages::NotifyObject> notifyEvent(notify);
	notifyEvent.msg.param1 = param1;
	notifyEvent.msg.param2 = param2;
	notifyEvent.sender = sender;
	HandleMsg(notifyEvent);
}

void Entity::RequestUse(const GameMessages::RequestUse& msg, Entity& user) {
	GameMessages::RequestUseEvent event(msg, user);
	// The trigger's INTERACT, then the script, then the components (MsgOrder)
	HandleMsg(event);
}

void Entity::OnUse(Entity* originator) {
	GameMessages::RequestUse msg;
	msg.target = originator->GetObjectID();
	msg.object = m_ObjectID;
	RequestUse(msg, *originator);
}

void Entity::OnHitOrHealResult(Entity* attacker, int32_t damage) {
	GameMessages::HitOrHealResult result;
	result.attacker = attacker;
	result.damage = damage;
	HandleMsg(result);
}

void Entity::OnHit(Entity* attacker) {
	TriggerEvent(eTriggerEventType::HIT, attacker);
	GameMessages::OnHit hit;
	hit.attacker = attacker;
	HandleMsg(hit);
}

void Entity::OnZonePropertyEditBegin() {
	GetScript()->OnZonePropertyEditBegin(this);
}

void Entity::OnZonePropertyEditEnd() {
	GetScript()->OnZonePropertyEditEnd(this);
}

void Entity::OnZonePropertyModelPlaced(Entity* player) {
	GameMessages::ZonePropertyModelPlaced placed;
	placed.player = player;
	HandleMsg(placed);
}

void Entity::OnZonePropertyModelPickedUp(Entity* player) {
	GameMessages::ZonePropertyModelPickedUp pickedUp;
	pickedUp.player = player;
	HandleMsg(pickedUp);
}

void Entity::OnZonePropertyModelRemoved(Entity* player) {
	GameMessages::ZonePropertyModelRemoved removed;
	removed.player = player;
	HandleMsg(removed);
}

void Entity::OnZonePropertyModelRemovedWhileEquipped(Entity* player) {
	GameMessages::ZonePropertyModelRemovedWhileEquipped removed;
	removed.player = player;
	HandleMsg(removed);
}

void Entity::OnActivityNotify(GameMessages::ActivityNotify& notify) {
	HandleMsg(notify);
}

void Entity::OnChildLoaded(GameMessages::ChildLoaded& childLoaded) {
	HandleMsg(childLoaded);
}

void Entity::NotifyPlayerResurrectionFinished(GameMessages::PlayerResurrectionFinished& msg) {
	for (const auto& scriptList : m_Subscriptions | std::views::values) {
		auto it = scriptList.find("PlayerResurrectionFinished");
		if (it == scriptList.end()) continue;

		it->second->NotifyPlayerResurrectionFinished(*this, msg);
	}
}

void Entity::RequestActivityExit(LWOOBJID player, bool canceled) {
	GameMessages::NetGameMsgEvent<GameMessages::RequestActivityExit> exit;
	exit.msg.target = m_ObjectID;
	exit.msg.userID = player;
	exit.msg.bUserCancel = canceled;
	exit.target = m_ObjectID;
	ScriptComponent::Forward(*this, exit);
}

CppScripts::Script* const Entity::GetScript() const {
	auto* scriptComponent = GetComponent<ScriptComponent>();
	auto* script = scriptComponent ? scriptComponent->GetScript() : CppScripts::GetInvalidScript();
	DluAssert(script != nullptr);
	return script;
}

void Entity::Smash(const LWOOBJID source, const eKillType killType, const std::u16string& deathType) {
	if (!m_PlayerIsReadyForUpdates) return;

	auto* destroyableComponent = GetComponent<DestroyableComponent>();
	if (destroyableComponent == nullptr) {
		Kill(Game::entityManager->GetEntity(source));
		return;
	}
	destroyableComponent->Smash(source, killType, deathType);
}

void Entity::Kill(Entity* murderer, const eKillType killType) {
	if (!m_PlayerIsReadyForUpdates) return;

	if (auto* const destroyable = GetComponent<DestroyableComponent>()) {
		destroyable->Die(murderer, killType);
		return;
	}

	// No destroyable component: the object hears its death (die callbacks, then Die naming the killer), its spawner is
	// told, and it goes at once
	RunDieCallbacks();
	GameMessages::NetGameMsgEvent<GameMessages::Die> die;
	die.msg.target = m_ObjectID;
	die.msg.killerID = murderer ? murderer->GetObjectID() : LWOOBJID_EMPTY;
	die.msg.killType = killType;
	die.target = m_ObjectID;
	die.sender = murderer;
	HandleMsg(die);
	NotifySpawnerOfDeath();
	if (!IsPlayer()) Game::entityManager->DestroyEntity(this);
}

void Entity::NotifySpawnerOfDeath() const {
	if (m_SpawnerObjectID == LWOOBJID_EMPTY) return;
	GameMessages::NotifySpawnerOfDeath notify;
	notify.objectID = m_ObjectID;
	notify.Send(m_SpawnerObjectID);
}

bool Entity::MsgGetSpawnedObjectSpawnerInfo(GameMessages::GetSpawnedObjectSpawnerInfo& msg) {
	if (m_SpawnerObjectID == LWOOBJID_EMPTY) return false;
	msg.spawnerID = m_SpawnerObjectID;
	msg.spawnerNodeIndex = m_SpawnerNodeIndex;
	return true;
}

void Entity::AddDieCallback(const std::function<void()>& callback) {
	m_DieCallbacks.push_back(callback);
}

void Entity::RunDieCallbacks() {
	const auto callbacks = std::move(m_DieCallbacks);
	m_DieCallbacks.clear();
	for (const auto& callback : callbacks) callback();
}

void Entity::ScheduleDestroy(const float delay) {
	if (delay > 0.0f) AddCallbackTimer(delay, [this]() { Game::entityManager->DestroyEntity(this); });
	else Game::entityManager->DestroyEntity(this);
}

void Entity::AddCollisionPhantomCallback(const std::function<void(Entity* target)>& callback) {
	m_PhantomCollisionCallbacks.push_back(callback);
}

void Entity::AddQuickBuildCompleteCallback(const std::function<void(Entity* user)>& callback) const {
	auto* quickBuildComponent = GetComponent<QuickBuildComponent>();
	if (quickBuildComponent != nullptr) {
		quickBuildComponent->AddQuickBuildCompleteCallback(callback);
	}
}

bool Entity::GetIsDead() const {
	DestroyableComponent* dest = GetComponent<DestroyableComponent>();
	return dest && dest->GetArmor() == 0 && dest->GetHealth() == 0;
}

// The client keeps an object's children as a set of ids (LWOGameObject::childObjects): once each, in id order
void Entity::AddChild(Entity* child) {
	if (!child) return;
	const auto id = child->GetObjectID();
	const auto it = std::ranges::lower_bound(m_ChildEntities, id, {}, [](const Entity* entity) { return entity ? entity->GetObjectID() : LWOOBJID_EMPTY; });
	if (it != m_ChildEntities.end() && *it && (*it)->GetObjectID() == id) return;
	m_IsParentChildDirty = true;
	m_ChildEntities.insert(it, child);
}

void Entity::RemoveChild(Entity* child) {
	if (!child) return;
	uint32_t entityPosition = 0;
	while (entityPosition < m_ChildEntities.size()) {
		auto* const childEntity = m_ChildEntities[entityPosition];
		if (!childEntity || childEntity->GetObjectID() == child->GetObjectID()) {
			m_IsParentChildDirty = true;
			m_ChildEntities.erase(m_ChildEntities.begin() + entityPosition);
		} else {
			entityPosition++;
		}
	}
}

void Entity::RemoveParent() {
	this->m_ParentEntity = nullptr;
	m_IsParentChildDirty = true;
}

void Entity::ApplyMatchingConfig(const LwoNameValue& config) {
	for (const auto& value : config.values | std::views::values) {
		// Each value again under "matching.<key>", read back from its own text
		LwoNameValue::LDFPtr renamed(value ? LDFBaseData::DataFromString("matching." + value->GetString()) : nullptr);
		if (renamed) m_StoredConfig.values.insert_or_assign(renamed->GetKey(), std::move(renamed));
	}
}

void Entity::SetStoredConfigData(const LwoNameValue& config) {
	for (const auto& [name, value] : config.values) {
		if (value) m_StoredConfig.values.insert_or_assign(name, value->Copy());
	}
}

void Entity::SetParentObj(Entity* parent) {
	if (parent == this) parent = nullptr;
	if (parent == m_ParentEntity) return;
	if (m_ParentEntity) {
		m_ParentEntity->RemoveChild(this);
		GameMessages::ChildDetached childDetached;
		childDetached.target = m_ParentEntity->GetObjectID();
		childDetached.childID = m_ObjectID;
		m_ParentEntity->HandleMsg(childDetached);
	}
	m_ParentEntity = parent;
	m_IsParentChildDirty = true;
	if (!parent) return;
	parent->AddChild(this);
	GameMessages::ChildLoaded childLoaded;
	childLoaded.target = parent->GetObjectID();
	childLoaded.childID = m_ObjectID;
	childLoaded.templateID = GetLOT();
	parent->OnChildLoaded(childLoaded);
}

void Entity::AddTimer(const std::string& name, float time) {
	m_PendingTimers.emplace_back(name, time);
}

void Entity::AddCallbackTimer(float time, const std::function<void()> callback) {
	m_PendingCallbackTimers.emplace_back(time, callback);
}

bool Entity::HasTimer(const std::string& name) {
	return std::find(m_Timers.begin(), m_Timers.end(), name) != m_Timers.end();
}

void Entity::CancelCallbackTimers() {
	// The script's OnStartup was one of them: it will not come
	m_ScriptStartupPending = false;
	m_CallbackTimers.clear();
	m_PendingCallbackTimers.clear();
}

void Entity::ScheduleKillAfterUpdate(Entity* murderer) {
	Game::entityManager->ScheduleForKill(this);

	if (murderer) m_ScheduleKiller = murderer;
}

void Entity::CancelTimer(const std::string& name) {
	for (int i = 0; i < m_Timers.size(); i++) {
		if (m_Timers[i] == name) {
			m_Timers.erase(m_Timers.begin() + i);
			return;
		}
	}
}

void Entity::CancelTimersNamed(const std::string& name) {
	std::erase_if(m_Timers, [&name](const EntityTimer& timer) { return timer == name; });
	std::erase_if(m_PendingTimers, [&name](const EntityTimer& timer) { return timer == name; });
}

void Entity::CancelAllTimers() {
	// The script's OnStartup was one of them: it will not come
	m_ScriptStartupPending = false;
	m_Timers.clear();
	m_PendingTimers.clear();
	m_CallbackTimers.clear();
	m_PendingCallbackTimers.clear();
}

bool Entity::IsPlayer() const {
	return m_TemplateID == 1 && GetSystemAddress() != UNASSIGNED_SYSTEM_ADDRESS;
}

void Entity::TriggerEvent(eTriggerEventType event, Entity* optionalTarget) const {
	auto* const triggerComponent = GetComponent<TriggerComponent>();
	if (triggerComponent) triggerComponent->TriggerEvent(event, optionalTarget);
}

Entity* Entity::GetOwner() const {
	if (m_OwnerOverride != LWOOBJID_EMPTY) {
		auto* other = Game::entityManager->GetEntity(m_OwnerOverride);

		if (other != nullptr) {
			return other->GetOwner();
		}
	}

	return const_cast<Entity*>(this);
}

const NiPoint3& Entity::GetDefaultPosition() const {
	return m_DefaultPosition;
}

const NiQuaternion& Entity::GetDefaultRotation() const {
	return m_DefaultRotation;
}

float Entity::GetDefaultScale() const {
	return m_Scale;
}

void Entity::SetOwnerOverride(const LWOOBJID value) {
	m_OwnerOverride = value;
}

bool Entity::GetIsGhostingCandidate() const {
	return m_IsGhostingCandidate;
}

int8_t Entity::GetObservers() const {
	return m_Observers;
}

void Entity::SetObservers(int8_t value) {
	if (value < 0) {
		value = 0;
	}

	m_Observers = value;
}

void Entity::Sleep() const {
	auto* baseCombatAIComponent = GetComponent<BaseCombatAIComponent>();

	if (baseCombatAIComponent != nullptr) {
		baseCombatAIComponent->Sleep();
	}
}

void Entity::Wake() const {
	auto* baseCombatAIComponent = GetComponent<BaseCombatAIComponent>();

	if (baseCombatAIComponent != nullptr) {
		baseCombatAIComponent->Wake();
	}
}

bool Entity::IsSleeping() const {
	return m_IsGhostingCandidate && m_Observers == 0;
}


NiPoint3 Entity::GetPosition() const {
	GameMessages::GetPosition posMsg{};
	posMsg.pos = NiPoint3Constant::ZERO;
	HandleMsg(posMsg);
	return posMsg.pos;
}

const NiQuaternion& Entity::GetRotation() const {
	auto* controllable = GetComponent<ControllablePhysicsComponent>();

	if (controllable != nullptr) {
		return controllable->GetRotation();
	}

	auto* phantom = GetComponent<PhantomPhysicsComponent>();

	if (phantom != nullptr) {
		return phantom->GetRotation();
	}

	auto* simple = GetComponent<SimplePhysicsComponent>();

	if (simple != nullptr) {
		return simple->GetRotation();
	}

	auto* vehicel = GetComponent<HavokVehiclePhysicsComponent>();

	if (vehicel != nullptr) {
		return vehicel->GetRotation();
	}

	auto* rigidBodyPhantomPhysicsComponent = GetComponent<RigidbodyPhantomPhysicsComponent>();

	if (rigidBodyPhantomPhysicsComponent != nullptr) {
		return rigidBodyPhantomPhysicsComponent->GetRotation();
	}

	if (const auto* const projectile = GetComponent<ProjectilePhysicsComponent>()) return projectile->GetRotation();

	return QuatUtils::IDENTITY;
}

void Entity::SetPosition(const NiPoint3& position) {
	auto* controllable = GetComponent<ControllablePhysicsComponent>();

	if (controllable != nullptr) {
		controllable->SetPosition(position);
	}

	auto* phantom = GetComponent<PhantomPhysicsComponent>();

	if (phantom != nullptr) {
		phantom->SetPosition(position);
	}

	auto* simple = GetComponent<SimplePhysicsComponent>();

	if (simple != nullptr) {
		simple->SetPosition(position);
	}

	auto* vehicel = GetComponent<HavokVehiclePhysicsComponent>();

	if (vehicel != nullptr) {
		vehicel->SetPosition(position);
	}

	auto* rigidBodyPhantomPhysicsComponent = GetComponent<RigidbodyPhantomPhysicsComponent>();

	if (rigidBodyPhantomPhysicsComponent != nullptr) {
		rigidBodyPhantomPhysicsComponent->SetPosition(position);
	}

	if (auto* const projectile = GetComponent<ProjectilePhysicsComponent>()) projectile->SetPosition(position);

	Game::entityManager->SerializeEntity(this);
}

void Entity::SetRotation(const NiQuaternion& rotation) {
	auto* controllable = GetComponent<ControllablePhysicsComponent>();

	if (controllable != nullptr) {
		controllable->SetRotation(rotation);
	}

	auto* phantom = GetComponent<PhantomPhysicsComponent>();

	if (phantom != nullptr) {
		phantom->SetRotation(rotation);
	}

	auto* simple = GetComponent<SimplePhysicsComponent>();

	if (simple != nullptr) {
		simple->SetRotation(rotation);
	}

	auto* vehicel = GetComponent<HavokVehiclePhysicsComponent>();

	if (vehicel != nullptr) {
		vehicel->SetRotation(rotation);
	}

	auto* rigidBodyPhantomPhysicsComponent = GetComponent<RigidbodyPhantomPhysicsComponent>();

	if (rigidBodyPhantomPhysicsComponent != nullptr) {
		rigidBodyPhantomPhysicsComponent->SetRotation(rotation);
	}

	if (auto* const projectile = GetComponent<ProjectilePhysicsComponent>()) projectile->SetRotation(rotation);

	Game::entityManager->SerializeEntity(this);
}

void Entity::SetVelocity(const NiPoint3& velocity) {
	auto* controllable = GetComponent<ControllablePhysicsComponent>();

	if (controllable != nullptr) {
		controllable->SetVelocity(velocity);
	}

	auto* simple = GetComponent<SimplePhysicsComponent>();

	if (simple != nullptr) {
		simple->SetVelocity(velocity);
	}

	Game::entityManager->SerializeEntity(this);
}

const NiPoint3& Entity::GetVelocity() const {
	auto* controllable = GetComponent<ControllablePhysicsComponent>();

	if (controllable != nullptr) {
		return controllable->GetVelocity();
	}

	auto* simple = GetComponent<SimplePhysicsComponent>();

	if (simple != nullptr) {
		return simple->GetVelocity();
	}

	return NiPoint3Constant::ZERO;
}

bool Entity::GetBoolean(const std::u16string& name) const {
	return GetVar<bool>(name);
}

int32_t Entity::GetI32(const std::u16string& name) const {
	return GetVar<int32_t>(name);
}

int64_t Entity::GetI64(const std::u16string& name) const {
	return GetVar<int64_t>(name);
}

void Entity::SetBoolean(const std::u16string& name, const bool value) {
	SetVar(name, value);
}

void Entity::SetI32(const std::u16string& name, const int32_t value) {
	SetVar(name, value);
}

void Entity::SetI64(const std::u16string& name, const int64_t value) {
	SetVar(name, value);
}

bool Entity::HasVar(const std::u16string& name) const {
	return m_Settings.values.contains(name);
}

uint16_t Entity::GetNetworkId() const {
	return m_NetworkID;
}

void Entity::SetNetworkId(const uint16_t id) {
	m_NetworkID = id;
}

void Entity::SendNetworkVar(const std::string& data, const SystemAddress& sysAddr) {
	GameMessages::ScriptNetworkVarUpdate scriptVar;
	scriptVar.target = this->GetObjectID();
	scriptVar.tableOfVars = GeneralUtils::ASCIIToUTF16(data);
	scriptVar.Send(sysAddr);
}

const LDFBaseData* const Entity::GetVarData(const std::u16string& name) const {
	const auto itr = m_Settings.values.find(name);
	return itr != m_Settings.values.cend() ? itr->second.get() : nullptr;
}

std::string Entity::GetVarAsString(const std::u16string& name) const {
	const auto* const data = GetVarData(name);
	return data ? data->GetValueAsString() : "";
}

void Entity::AddToGroup(const std::string& group) {
	if (std::ranges::find(m_Groups, group) == m_Groups.end()) {
		m_Groups.push_back(group);
		m_GroupJoinOrder[group] = ++g_JoinCounter;
	}
}

uint64_t Entity::GetGroupJoinOrder(const std::string& group) const {
	const auto it = m_GroupJoinOrder.find(group);
	return it != m_GroupJoinOrder.end() ? it->second : m_CreationOrder;
}

void Entity::RemoveFromGroup(const std::string& group) {
	std::erase(m_Groups, group);
	m_GroupJoinOrder.erase(group);
}

uint8_t Entity::GetCollectibleID() const {
	auto* collectible = GetComponent<CollectibleComponent>();
	return collectible ? collectible->GetCollectibleId() : 0;
}

const SystemAddress& Entity::GetSystemAddress() const {
	auto* characterComponent = GetComponent<CharacterComponent>();
	return characterComponent ? characterComponent->GetSystemAddress() : UNASSIGNED_SYSTEM_ADDRESS;
}

const NiPoint3& Entity::GetRespawnPosition() const {
	auto* characterComponent = GetComponent<CharacterComponent>();
	return characterComponent ? characterComponent->GetRespawnPosition() : NiPoint3Constant::ZERO;
}

const NiQuaternion& Entity::GetRespawnRotation() const {
	auto* characterComponent = GetComponent<CharacterComponent>();
	return characterComponent ? characterComponent->GetRespawnRotation() : QuatUtils::IDENTITY;
}

void Entity::SetRespawnPos(const NiPoint3& position) const {
	auto* characterComponent = GetComponent<CharacterComponent>();
	if (characterComponent) characterComponent->SetRespawnPos(position);
}

void Entity::SetRespawnRot(const NiQuaternion& rotation) const {
	auto* characterComponent = GetComponent<CharacterComponent>();
	if (characterComponent) characterComponent->SetRespawnRot(rotation);
}

int32_t Entity::GetCollisionGroup() const {
	for (const auto* component : m_ComponentOrder) {
		auto* compToCheck = dynamic_cast<const PhysicsComponent*>(component);
		if (compToCheck) {
			return compToCheck->GetCollisionGroup();
		}
	}

	return 0;
}

// LWOGameObject::PassMessageToComponents: every handler registered for the message, in registration
// order; only the ones there when the call starts (the client copies the list first; GetPosition is too hot for a copy)
bool Entity::HandleMsg(GameMessages::GameMsg& msg) const {
	bool handled = false;
	if (const auto it = m_MsgHandlers.find(msg.msgId); it != m_MsgHandlers.end()) {
		const auto& handlers = it->second;
		for (size_t i = 0, count = handlers.size(); i < count; i++) {
			if (handlers[i].handler) handled |= handlers[i].handler(msg);
		}
	}
	if (!m_NotificationRequests.empty()) NotifyRequesters(msg);

	return handled;
}

bool Entity::AddNotificationRequest(const LWOOBJID requester, const MessageType::Game msgId, CppScripts::Script* const script) {
	const NotificationRequest request{ requester, msgId, script };
	if (!script || std::ranges::find(m_NotificationRequests, request) != m_NotificationRequests.end()) return false;
	m_NotificationRequests.push_back(request);
	auto* const requesterEntity = Game::entityManager ? Game::entityManager->GetEntity(requester) : nullptr;
	if (requesterEntity && std::ranges::find(requesterEntity->m_NotificationTargets, m_ObjectID) == requesterEntity->m_NotificationTargets.end()) {
		requesterEntity->m_NotificationTargets.push_back(m_ObjectID);
	}
	return true;
}

void Entity::CancelNotificationRequest(const LWOOBJID requester, const MessageType::Game msgId, CppScripts::Script* const script) {
	std::erase(m_NotificationRequests, NotificationRequest{ requester, msgId, script });
	if (std::ranges::any_of(m_NotificationRequests, [requester](const NotificationRequest& r) { return r.requester == requester; })) return;
	if (auto* const requesterEntity = Game::entityManager ? Game::entityManager->GetEntity(requester) : nullptr) requesterEntity->ForgetNotificationTarget(m_ObjectID);
}

void Entity::CancelNotificationRequestsBy(CppScripts::Script* const script) {
	// a copy: cancelling the last request on a target forgets it
	const auto targets = m_NotificationTargets;
	for (const auto targetID : targets) {
		auto* const target = Game::entityManager ? Game::entityManager->GetEntity(targetID) : nullptr;
		if (!target) continue;
		const auto requests = target->m_NotificationRequests;
		for (const auto& request : requests) {
			if (request.requester == m_ObjectID && request.script == script) target->CancelNotificationRequest(m_ObjectID, request.msgId, script);
		}
	}
}

void Entity::DropNotificationRequestsFrom(const LWOOBJID requester) {
	std::erase_if(m_NotificationRequests, [requester](const NotificationRequest& r) { return r.requester == requester; });
}

void Entity::ForgetNotificationTarget(const LWOOBJID target) {
	std::erase(m_NotificationTargets, target);
}

void Entity::NotifyRequesters(GameMessages::GameMsg& msg) const {
	// A copy: a callback may cancel its request, or others
	const auto requests = m_NotificationRequests;
	for (const auto& request : requests) {
		if (request.msgId != msg.msgId) continue;
		// cancelled by an earlier callback of this dispatch
		if (std::ranges::find(m_NotificationRequests, request) == m_NotificationRequests.end()) continue;
		auto* const requester = Game::entityManager ? Game::entityManager->GetEntity(request.requester) : nullptr;
		if (requester) request.script->OnNotification(*requester, const_cast<Entity&>(*this), msg);
	}
}

void Entity::RegisterMsg(const MessageType::Game msgId, std::function<bool(GameMessages::GameMsg&)> handler, const MsgOrder order) {
	auto& handlers = m_MsgHandlers[msgId];
	// After every handler of the same or an earlier order
	const auto position = std::ranges::find_if(handlers, [order](const MsgHandler& other) { return other.order > order; });
	handlers.insert(position, MsgHandler{ order, std::move(handler) });
}

bool Entity::MsgSetProximityRadius(GameMessages::SetProximityRadius& msg) {
	if (msg.radius <= 0.0f) {
		LOG("Object %llu (LOT %i) asked for a proximity radius of %f; ignored", m_ObjectID, m_TemplateID, msg.radius);
		return true;
	}
	SetProximityRadius(msg.radius, msg.name, msg.collisionGroup < 0 ? 0 : static_cast<uint32_t>(msg.collisionGroup));
	return true;
}

bool Entity::MsgGetName(GameMessages::GetName& msg) {
	if (IsPlayer() && m_Character) {
		msg.name = GeneralUtils::UTF8ToUTF16(m_Character->GetName());
	} else if (HasVar(u"npcName")) {
		msg.name = GeneralUtils::UTF8ToUTF16(GetVar<std::string>(u"npcName"));
	} else if (HasVar(u"name")) {
		msg.name = GeneralUtils::UTF8ToUTF16(GetVarAsString(u"name"));
	} else {
		msg.name = GeneralUtils::UTF8ToUTF16(CDClientManager::GetTable<CDObjectsTable>()->GetByID(m_TemplateID).name);
	}
	return true;
}

bool Entity::MsgSetRotation(GameMessages::SetRotation& msg) {
	SetRotation(NiQuaternion(msg.w, msg.x, msg.y, msg.z));
	if (Game::entityManager) Game::entityManager->SerializeEntity(this);
	return true;
}

bool Entity::MsgIsCharacter(GameMessages::IsCharacter& msg) {
	msg.isChar = IsPlayer();
	return true;
}

bool Entity::MsgGetType(GameMessages::GetType& msg) {
	msg.objType = CDClientManager::GetTable<CDObjectsTable>()->GetByID(m_TemplateID).type;
	return true;
}

bool Entity::MsgGetVersioningInfo(GameMessages::GetVersioningInfo& msg) {
	msg.bIsInternal = false;
	msg.iMajorRelease = 1;
	msg.iVersionRelease = 10;
	return true;
}

bool Entity::MsgGetParentObj(GameMessages::GetParentObj& msg) {
	msg.objIDParent = m_ParentEntity ? m_ParentEntity->GetObjectID() : LWOOBJID_EMPTY;
	return true;
}

bool Entity::MsgCheckListOfPreconditionsFromLua(GameMessages::CheckListOfPreconditionsFromLua& msg) {
	msg.bPass = true;
	const auto context = static_cast<PreconditionContext>(msg.Context);
	for (const auto& group : PreconditionExpression::Parse(msg.PreconditionsToCheck)) {
		if (group.empty()) continue;
		bool groupPasses = false;
		for (const auto condition : group) {
			if (Preconditions::Check(this, condition, context)) {
				groupPasses = true;
				break;
			}
		}
		if (groupPasses) continue;
		const auto& failed = Preconditions::Get(group.front());
		msg.bPass = false;
		msg.FailedPreconditionID = static_cast<int32_t>(group.front());
		msg.TargetAmount = static_cast<int32_t>(failed.GetCount());
		msg.TargetLOT = failed.GetValues().empty() ? LOT_NULL : static_cast<LOT>(failed.GetValues().front());
		break;
	}
	return true;
}

bool Entity::MsgCheckPrecondition(GameMessages::CheckPrecondition& msg) {
	const auto& precondition = Preconditions::Get(static_cast<uint32_t>(msg.PreconditionID));
	msg.bPass = precondition.Check(this, static_cast<PreconditionContext>(msg.Context));
	msg.iPreconditionType = static_cast<int32_t>(precondition.GetType());
	if (!msg.bPass) {
		msg.TargetAmount = static_cast<int32_t>(precondition.GetCount());
		msg.TargetLOT = precondition.GetValues().empty() ? LOT_NULL : static_cast<LOT>(precondition.GetValues().front());
	}
	return true;
}

bool Entity::MsgFaceTarget(GameMessages::FaceTarget& msg) {
	auto point = msg.location;
	if (msg.faceTarget != LWOOBJID_EMPTY) {
		const auto* const target = Game::entityManager ? Game::entityManager->GetEntity(msg.faceTarget) : nullptr;
		if (!target) return true;
		point = target->GetPosition();
	}
	auto rotation = QuatUtils::LookAt(GetPosition(), point);
	if (msg.degreesOff != 0.0f) rotation = QuatUtils::AxisAngle(NiPoint3Constant::UNIT_Y, msg.degreesOff * QuatUtils::PI_OVER_180) * rotation;
	SetRotation(rotation);
	if (Game::entityManager) Game::entityManager->SerializeEntity(this);
	return true;
}

bool Entity::MsgGetObjectsInGroup(GameMessages::GetObjectsInGroup& msg) {
	msg.objects.clear();
	if (!Game::entityManager) return true;
	auto members = Game::entityManager->GetEntitiesInGroup(msg.group);
	std::ranges::stable_sort(members, {}, [&msg](const Entity* entity) { return entity->GetGroupJoinOrder(msg.group); });
	for (const auto* const entity : members) {
		if (msg.ignoreSpawners && entity->GetLOT() == 176) continue;
		if (msg.ignoreSelf && entity->GetObjectID() == msg.target) continue;
		msg.objects.push_back(entity->GetObjectID());
	}
	return true;
}

bool Entity::MsgFireEventServerSide(GameMessages::NetGameMsgEvent<GameMessages::FireEventServerSide>& event) {
	// The server's own FireEvents go to OnFireEventServerSide directly
	if (!event.IsFromClient() || !event.sender) return false;
	auto& player = *event.sender;
	const auto& msg = event.msg;
	auto* const sender = Game::entityManager->GetEntity(msg.senderID);

	// A client's scripts fire events at the objects it has: never at another player, only at an object the server
	// sent to that client (live: every one of 514 captured sends went to an object constructed for the sender, none
	// to a player). Its scripts name as sender nobody, the object, another object or the client's own player, never
	// another player (none of the 514).
	const bool zonePlayer = msg.args == u"ZonePlayer";
	if (this != &player && (IsPlayer() || !EntityManager::IsSentTo(*this, player))) {
		// A refused launch strands the player in the rocket; say why
		if (zonePlayer) LOG("ZonePlayer from %llu at %llu (LOT %i) refused: the object was not sent to them (network id %u)", player.GetObjectID(), GetObjectID(), GetLOT(), GetNetworkId());
		return false;
	}
	if (sender && sender != &player && sender->IsPlayer()) {
		if (zonePlayer) LOG("ZonePlayer from %llu at %llu refused: its sender %llu is another player", player.GetObjectID(), GetObjectID(), sender->GetObjectID());
		return false;
	}

	if (zonePlayer) {
		auto* const rocketPad = GetComponent<RocketLaunchpadControlComponent>();
		// Only the player the pad launched: a client cannot send itself (or anyone) to another zone from any object
		if (!rocketPad || !rocketPad->HasLaunched(player)) {
			LOG("ZonePlayer from %llu at %llu (LOT %i) refused: %s", player.GetObjectID(), GetObjectID(), GetLOT(), rocketPad ? "the pad did not launch them" : "no launchpad");
			return false;
		}
		if (!rocketPad->ZonePlayer(player, event.sysAddr)) return false;
	}

	// The property browser or the multi-zone menu was closed without a launch, or the player died with it open
	// (LWOPropertyEntranceComponent::onPropertyEntranceSelected;
	// LWOMultiZoneEntranceComponent::MultiZoneEntranceSelected, Run)
	if (msg.args == u"CancelLaunch" && (HasComponent(eReplicaComponentType::PROPERTY_ENTRANCE) || HasComponent(eReplicaComponentType::MULTI_ZONE_ENTRANCE))) {
		PropertyEntranceComponent::CancelLaunch(player);
	}

	OnFireEventServerSide(sender, GeneralUtils::UTF16ToWTF8(msg.args), msg.param1, msg.param2, msg.param3, true);
	return true;
}

bool Entity::MsgReportOffensiveModel(GameMessages::NetGameMsgEvent<GameMessages::ReportOffensiveModel>& event) {
	// Reported by the sender's character, whichever object it was addressed to
	if (!event.IsFromClient() || !event.sender) return false;
	PlayerReports::ReportOffensiveModel(event.sender, event.msg.description, event.msg.offensiveObjectID);
	return true;
}

bool Entity::MsgReportOffensiveProperty(GameMessages::NetGameMsgEvent<GameMessages::ReportOffensiveProperty>& event) {
	if (!event.IsFromClient() || !event.sender) return false;
	PlayerReports::ReportOffensiveProperty(event.sender, event.msg.description, event.msg.propertyPlaqueObjectID);
	return true;
}

bool Entity::MsgModularBuildMoveAndEquip(GameMessages::NetGameMsgEvent<GameMessages::ModularBuildMoveAndEquip>& event) {
	// Acts only on the sender's own player and its items, whichever object it was addressed to
	if (!event.IsFromClient() || !event.sender) return false;
	if (auto* const inventory = event.sender->GetComponent<InventoryComponent>()) inventory->MoveModularBuildToModels(event.msg.templateID);
	return true;
}

bool Entity::MsgModularBuildConvertModel(GameMessages::NetGameMsgEvent<GameMessages::ModularBuildConvertModel>& event) {
	if (!event.IsFromClient() || !event.sender) return false;
	if (auto* const inventory = event.sender->GetComponent<InventoryComponent>()) inventory->DisassembleModularBuild(event.msg.modelID);
	return true;
}

bool Entity::MsgUnUseBBBModel(GameMessages::NetGameMsgEvent<GameMessages::UnUseBBBModel>& event) {
	if (!event.IsFromClient() || !event.sender) return false;
	// The sender's own building session puts its model back
	if (auto* const bbb = event.sender->GetComponent<BBBComponent>()) bbb->ReturnModel(event.msg.modelID, event.msg.bHasWorldTransform, event.msg.worldPos, event.msg.worldRot);
	return true;
}

bool Entity::MsgRequestServerObjectInfo(GameMessages::RequestServerObjectInfoEvent& event) {
	const auto& requestInfo = event.msg;
	// The object the report is for answers it; the message may be addressed to another
	if (requestInfo.targetForReport != m_ObjectID) {
		auto* const reported = Game::entityManager->GetEntity(requestInfo.targetForReport);
		if (!reported) {
			LOG("Failed to find target %llu", requestInfo.targetForReport);
			return false;
		}
		return reported->HandleMsg(event);
	}
	AMFArrayValue response;
	response.Insert("visible", true);
	response.Insert("objectID", std::to_string(m_ObjectID));
	response.Insert("serverInfo", true);
	GameMessages::GetObjectReportInfo info{};
	info.clientID = requestInfo.clientId;
	info.bVerbose = requestInfo.bVerbose;
	info.info = response.InsertArray("data");
	auto& objectInfo = info.info->PushDebug("Object Details");
	auto* table = CDClientManager::GetTable<CDObjectsTable>();

	const auto& objTableInfo = table->GetByID(GetLOT());

	objectInfo.PushDebug<AMFStringValue>("Name", "name") = objTableInfo.name;
	objectInfo.PushDebug<AMFIntValue>("Template ID(LOT)", "LOT") = GetLOT();
	objectInfo.PushDebug<AMFStringValue>("Object ID", "LWOOBJID") = std::to_string(GetObjectID());
	objectInfo.PushDebug<AMFStringValue>("Spawner's Object ID", "LWOOBJID") = std::to_string(GetSpawnerID());
	objectInfo.PushDebug<AMFStringValue>("Owner override", "LWOOBJID") = std::to_string(m_OwnerOverride);
	auto& children = objectInfo.PushDebug("Child Objects");
	int i = 1;
	for (const auto* child : m_ChildEntities) {
		if (child) children.PushDebug<AMFStringValue>("Child " + std::to_string(i++), "LWOOBJID") = std::to_string(child->GetObjectID());
	}

	auto& componentDetails = objectInfo.PushDebug("Component Information");
	for (const auto [id, component] : m_Components) {
		componentDetails.PushDebug(StringifiedEnum::ToString(id));
	}

	auto& configData = objectInfo.PushDebug("Config Data");
	for (const auto& config : m_Settings.values | std::views::values) {
		configData.PushDebug<AMFStringValue>(GeneralUtils::UTF16ToWTF8(config->GetKey())) = config->GetValueAsString();
	}

	HandleMsg(info);

	auto* client = Game::entityManager->GetEntity(requestInfo.clientId);
	if (client) {
		GameMessages::UIMessageServerToAllClients uiMessage;
		uiMessage.strMessageName = "ToggleObjectDebugger";
		uiMessage.args = std::move(response);
		uiMessage.SendToClient(client->GetSystemAddress());
	}
	return true;
}

bool Entity::MsgUse(GameMessages::Use& msg) {
	auto* const user = Game::entityManager->GetEntity(msg.user);
	if (!user) {
		LOG("Object %llu: a Use without a user (%llu)", m_ObjectID, msg.user);
		return true;
	}
	auto* const used = msg.targetObject == LWOOBJID_EMPTY || msg.targetObject == m_ObjectID ? this : Game::entityManager->GetEntity(msg.targetObject);
	if (!used) return true;
	GameMessages::RequestUse use;
	use.target = user->GetObjectID();
	use.object = used->GetObjectID();
	use.secondary = msg.secondary;
	use.bIsMultiInteractUse = msg.bIsMultiInteractUse;
	use.multiInteractID = msg.multiInteractID;
	use.multiInteractType = msg.multiInteractType;
	used->RequestUse(use, *user);
	return true;
}

bool Entity::MsgChildRemoved(GameMessages::ChildRemoved& msg) {
	ScriptComponent::Forward(*this, msg);
	return true;
}

void Entity::NotifyCelebrationCompleted() {
	// A copy: a script may cancel its request
	const auto subscriptions = m_Subscriptions;
	for (const auto& [subscriberID, scripts] : subscriptions) {
		const auto it = scripts.find("CelebrationCompleted");
		if (it == scripts.end()) continue;
		auto* const subscriber = Game::entityManager->GetEntity(subscriberID);
		if (subscriber) it->second->NotifyCelebrationCompleted(subscriber, this);
	}
}

void Entity::NotifyPlayerRailArrived(const std::u16string& pathName, const int32_t waypointNumber) {
	const auto subscriptions = m_Subscriptions;
	for (const auto& [subscriberID, scripts] : subscriptions) {
		const auto it = scripts.find("PlayerRailArrivedNotification");
		if (it == scripts.end()) continue;
		auto* const subscriber = Game::entityManager->GetEntity(subscriberID);
		if (subscriber) it->second->NotifyPlayerRailArrived(subscriber, this, pathName, waypointNumber);
	}
}

bool Entity::MsgAddObjectToGroup(GameMessages::AddObjectToGroup& msg) {
	if (!msg.group.empty()) AddToGroup(msg.group);
	return true;
}

bool Entity::MsgRemoveObjectFromGroup(GameMessages::RemoveObjectFromGroup& msg) {
	if (!msg.group.empty()) RemoveFromGroup(msg.group);
	return true;
}

bool Entity::MsgGetItemOwner(GameMessages::GetItemOwner& msg) {
	msg.ownerID = GetOwner()->GetObjectID();
	return true;
}

bool Entity::MsgGetInteractionDistance(GameMessages::GetInteractionDistance& msg) {
	msg.fDistance = GetInteractionDistance();
	return true;
}

bool Entity::MsgGetGMLevel(GameMessages::GetGMLevel& msg) {
	const auto level = IsPlayer() ? GetGMLevel() : eGameMasterLevel::CIVILIAN;
	msg.ucGMLevel = static_cast<uint8_t>(level);
	msg.bIsGM = level > eGameMasterLevel::CIVILIAN;
	return true;
}

bool Entity::MsgGetCurrentSpeed(GameMessages::GetCurrentSpeed& msg) {
	msg.fSpeed = GetVelocity().Length();
	return true;
}

bool Entity::MsgCreatePositionString(GameMessages::CreatePositionString& msg) {
	msg.string = GeneralUtils::to_u16string(msg.x) + u'\x1F' + GeneralUtils::to_u16string(msg.y) + u'\x1F' + GeneralUtils::to_u16string(msg.z);
	return true;
}

bool Entity::MsgHasComponentType(GameMessages::HasComponentType& msg) {
	msg.bHasComponent = HasComponent(static_cast<eReplicaComponentType>(msg.iComponent));
	return true;
}

bool Entity::MsgGetLinearVelocity(GameMessages::GetLinearVelocity& msg) {
	msg.linVelocity = GetVelocity();
	return true;
}

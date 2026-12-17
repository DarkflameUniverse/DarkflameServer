set(DGAME_DCOMPONENTS_SOURCES
	"Vendor/AchievementVendorComponent.cpp"
	"Activity/ActivityComponent.cpp"
	"Activity/MiniGameControlComponent.cpp"
	"BaseCombatAIComponent.cpp"
	"BouncerComponent.cpp"
	"BuffComponent.cpp"
	"Property/BuildBorderComponent.cpp"
	"Character/CharacterComponent.cpp"
	"CollectibleComponent.cpp"
	"CraftingComponent.cpp"
	"Physics/ControllablePhysicsComponent.cpp"
	"DestroyableComponent.cpp"
	"Vendor/DonationVendorComponent.cpp"
	"Character/FlagComponent.cpp"
	"FactionTriggerComponent.cpp"
	"RacingStatsComponent.cpp"
	"Character/PetControlComponent.cpp"
	"Character/PlayerPetTamingComponent.cpp"
	"Character/TeamsComponent.cpp"
	"Character/TradeComponent.cpp"
	"Character/GhostComponent.cpp"
	"InventoryComponent.cpp"
	"ItemComponent.cpp"
	"Character/LevelProgressionComponent.cpp"
	"LUPExhibitComponent.cpp"
	"Character/MissionComponent.cpp"
	"Character/MountControlComponent.cpp"
	"MissionOfferComponent.cpp"
	"ModelComponent.cpp"
	"ModuleAssemblyComponent.cpp"
	"MovementAIComponent.cpp"
	"MovingPlatformComponent.cpp"
	"PetComponent.cpp"
	"Physics/PhantomPhysicsComponent.cpp"
	"Physics/PhysicsComponent.cpp"
	"Physics/PhysicsFootprints.cpp"
	"Character/PlayerForcedMovementComponent.cpp"
	"PossessableComponent.cpp"
	"Character/PossessorComponent.cpp"
	"Property/PropertyComponent.cpp"
	"Property/PropertyEditorComponent.cpp"
	"Property/PropertyEntranceComponent.cpp"
	"Property/PropertyManagementComponent.cpp"
	"Property/PropertyManagementReputation.cpp"
	"Property/PropertyVendorComponent.cpp"
	"Property/HeadspacePicker.cpp"
	"ProximityMonitorComponent.cpp"
	"Activity/GateRushComponent.cpp"
	"Activity/RacingControlComponent.cpp"
	"RailActivatorComponent.cpp"
	"RollerComponent.cpp"
	"ArcadeComponent.cpp"
	"ChoiceBuildComponent.cpp"
	"Activity/QuickBuildComponent.cpp"
	"RenderComponent.cpp"
	"Physics/ProjectilePhysicsComponent.cpp"
	"Physics/RigidbodyPhantomPhysicsComponent.cpp"
	"MultiZoneEntranceComponent.cpp"
	"RocketLaunchpadControlComponent.cpp"
	"Activity/ShootingGalleryComponent.cpp"
	"Physics/SimplePhysicsComponent.cpp"
	"SkillComponent.cpp"
	"Sound/SoundTriggerComponent.cpp"
	"ExhibitComponent.cpp"
	"SpawnerComponent.cpp"
	"SwitchComponent.cpp"
	"TriggerComponent.cpp"
	"Physics/HavokVehiclePhysicsComponent.cpp"
	"Vendor/BaseVendorComponent.cpp"
	"Vendor/VendorComponent.cpp"
	"BBBComponent.cpp"
	"ModularBuildComponent.cpp"
	"ScriptComponent.cpp"
)

add_library(dComponents OBJECT ${DGAME_DCOMPONENTS_SOURCES})
target_include_directories(dComponents PUBLIC ${DLU_COMPONENT_INCLUDE_DIRS}
	"${PROJECT_SOURCE_DIR}/dGame/dPropertyBehaviors" # via ModelComponent.h
	"${PROJECT_SOURCE_DIR}/dGame/dPropertyBehaviors/ControlBehaviorMessages"
	"${PROJECT_SOURCE_DIR}/dGame/dMission" # via MissionComponent.h
	"${PROJECT_SOURCE_DIR}/dGame/dBehaviors" # via InventoryComponent.h
	"${PROJECT_SOURCE_DIR}/dGame/dInventory" # via InventoryComponent.h
	PRIVATE
	"${PROJECT_SOURCE_DIR}/dCommon"
	"${PROJECT_SOURCE_DIR}/dCommon/dClient" # BBBComponent.cpp (the brick boxes a saved build is placed by)
	"${PROJECT_SOURCE_DIR}/dCommon/dEnums"
	"${PROJECT_SOURCE_DIR}/dDatabase/CDClientDatabase"
	"${PROJECT_SOURCE_DIR}/dDatabase/CDClientDatabase/CDClientTables"
	"${PROJECT_SOURCE_DIR}/dDatabase/GameDatabase"
	"${PROJECT_SOURCE_DIR}/dDatabase/GameDatabase/ITables"
	# dPhysics (via dpWorld.h)
	"${PROJECT_SOURCE_DIR}/thirdparty/recastnavigation/Recast/Include"
	"${PROJECT_SOURCE_DIR}/thirdparty/recastnavigation/Detour/Include"

	"${PROJECT_SOURCE_DIR}/dScripts/02_server/Map/General" # PetDigServer.h
	"${PROJECT_SOURCE_DIR}/dGame/dGameMessages" # direct
	"${PROJECT_SOURCE_DIR}/dGame/dUtilities" # direct Loot.h
	"${PROJECT_SOURCE_DIR}/dGame/dEntity" # via dZoneManager/Spawner.h
	"${PROJECT_SOURCE_DIR}/dZoneManager" # via BouncerComponent.cpp, ActivityComponent.cpp
	"${PROJECT_SOURCE_DIR}/dChatFilter" # via PetComponent.cpp
)
target_precompile_headers(dComponents REUSE_FROM dGameBase)

target_link_libraries(dComponents INTERFACE dBehaviors PRIVATE glm::glm)

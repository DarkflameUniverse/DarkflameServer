set(DCOMPONENTS_TESTS
	"DeletionRestrictionTests.cpp"
	"BuffComponentTests.cpp"
	"BaseCombatAIRadiiTests.cpp"
	"MovingPlatformComponentTests.cpp"
	"PlatformRiderTests.cpp"
	"ScriptComponentTests.cpp"
	"InventorySaveTests.cpp"
	"EquipMessagesTests.cpp"
	"FlagReceivedTests.cpp"
	"MissionReceivedTests.cpp"
	"ActivityReceivedTests.cpp"
	"BoxReceivedTests.cpp"
	"PossessionReceivedTests.cpp"
	"RacingReceivedTests.cpp"
	"DestroyableLevelConfigTests.cpp"
	"ProximityMonitorComponentTests.cpp"
	"SwitchComponentTests.cpp"
	"RailActivatorComponentTests.cpp"
	"GhostComponentSaveTests.cpp"
	"MountControlComponentTests.cpp"
	"ConstructionOnlyComponentTests.cpp"
	"PropertyEntranceComponentTests.cpp"
	"PropertyVendorComponentTests.cpp"
	"VendorBuybackTests.cpp"
	"RacingWrongWayTests.cpp"
	"RacingControlMessagesTests.cpp"
	"MiniGameControlComponentTests.cpp"
	"DestroyableComponentTests.cpp"
	"SkillListTests.cpp"
	"SkillReceivedTests.cpp"
	"CombatReceivedTests.cpp"
	"InventoryGroupTests.cpp"
	"ModelComponentTests.cpp"
	"ClientOnlyComponentTests.cpp"
	"PetComponentTests.cpp"
	"SimplePhysicsComponentTests.cpp"
	"MovementAIPathTests.cpp"
	"MovementBlockerScenarioTests.cpp"
	"SavingTests.cpp"
	"CharacterSaveFieldsTests.cpp"
	"CollectibleComponentTests.cpp"
	"CharacterReceivedTests.cpp"
	"MissionOfferTests.cpp"
	"MissionClientRulesTests.cpp"
	"MissionRewardSpaceTests.cpp"
	"ReplicaComponentOrderTests.cpp"
	"QuickBuildCompleteTests.cpp"
	"RocketLaunchTests.cpp"
	"ReplicaConstructionTests.cpp"
	"ReplicaDecoderTests.cpp"
	"CapturePropertyTests.cpp"
	"InventoryGroupTests.cpp"
	"InventoryMoveTests.cpp"
	"ItemRemovalTests.cpp"
	"InventoryReceivedTests.cpp"
	"UseItemResultTests.cpp"
	"LootMetricsTests.cpp"
	"SpawnerComponentTests.cpp"
	"SpawnOnSmashTests.cpp"
	"SkillComponentTests.cpp"
)

# Get the folder name and prepend it to the files above
get_filename_component(thisFolderName ${CMAKE_CURRENT_SOURCE_DIR} NAME)
list(TRANSFORM DCOMPONENTS_TESTS PREPEND "${thisFolderName}/")

# Export to parent scope
set(DCOMPONENTS_TESTS ${DCOMPONENTS_TESTS} PARENT_SCOPE)

# Copy test files to testing directory
add_subdirectory(TestData)
list(TRANSFORM COMPONENT_TEST_DATA PREPEND "${thisFolderName}/")
set(COMPONENT_TEST_DATA ${COMPONENT_TEST_DATA} PARENT_SCOPE)

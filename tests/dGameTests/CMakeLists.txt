set(DGAMETEST_SOURCES
	"GameDependencies.cpp"
	"CDClientMemoryBenchmark.cpp"
	"CDBehaviorParameterTableTests.cpp"
	"AmfStringReferenceTests.cpp"
	"BitStreamWriteBenchmark.cpp"
	"LoaderSnapshotTests.cpp"
	"GuildManagerTests.cpp"
	"ChatTeamsTests.cpp"
	"LUBitStreamTests.cpp"
	"MailIdPinTests.cpp"
	"MailPacketTests.cpp"
	"MatchmakingTests.cpp"
	"EconomyLedgerTests.cpp"
	"EntityUpdateOrderTests.cpp"
	"PlayerReportsLimitTests.cpp"
	"SlashCommandPermissionTests.cpp"
	"StaleSaveGuardTests.cpp"
	"ContrabandTests.cpp"
	"KnockbackTests.cpp"
	"DetourCrowdTests.cpp"
	"NavMeshPolyFlagsTests.cpp"
	"NavTileCacheTests.cpp"
	"ShootingGalleryTests.cpp"
	"ShootingGalleryBoxTests.cpp"
	"ScriptStatePerObjectTests.cpp"
	"MedusaScriptsTests.cpp"
	"AgLuaAIScriptsTests.cpp"
	"LupLuaAIScriptsTests.cpp"
	"YrkNpcScriptsTests.cpp"
	"FireTempleScriptsTests.cpp"
	"GpPrototypeScriptsTests.cpp"
	"CastleDefenseScriptsTests.cpp"
	"GfRaceInstancerTests.cpp"
	"NjPropertyScriptsTests.cpp"
	"ScriptConversionTests.cpp"
	"ScriptConversion12cTests.cpp"
	"ScriptConversion12dTests.cpp"
	"ScriptConversion12eTests.cpp"
	"DLUVanityZoneTransferTests.cpp"
	"ScriptConversion12fTests.cpp"
	"ScriptConversion12fBaseTests.cpp"
	"SaveLocationTests.cpp"
	"NjSpinnerTests.cpp"
	"LuaAITests.cpp"
	"BoxShapeTests.cpp"
	"CollisionFilterTests.cpp"
	"MovementBlockerTests.cpp"
	"ItemSetPassiveAbilityTests.cpp"
	"PowerUpStatisticTests.cpp"
	"PlayerStatisticTests.cpp"
	"BrickByBrickTests.cpp"
	"PropertyBoundsTests.cpp"
	"PropertyPathGroundTests.cpp"
	"ZoneDluPropertyTests.cpp"
	"PropertyBuildersTests.cpp"
	"ModularBuildTableTests.cpp"
	"NewsHotPropertiesTests.cpp"
	"PropertyRentRulesTests.cpp"
	"HotPropertySlotsTests.cpp"
	"LiveOpsRulesTests.cpp"
	"SlashCommandLevelsTests.cpp"
	"ModularBuildIdMigrationTests.cpp"
	"UgcManifestTests.cpp"
	"SceneGhostingTests.cpp"
	"HolidayEventsTests.cpp"
	"SetCurrencySourceTests.cpp"
	"LootDropPositionTests.cpp"
	"LootActivityCoinsTests.cpp"
	"PreconditionCheckTests.cpp"
	"PreconditionItemCostTests.cpp"
	"SpiderQueenTests.cpp"
	"GameSpellingsTests.cpp"
	"TacArcTests.cpp"
	"CDFdbTests.cpp"
	"CDPropertyTemplateTableTests.cpp"
	"CDClientReloadTests.cpp"
	"CDFdbBenchmark.cpp"
)

add_subdirectory(dComponentsTests)
list(APPEND DGAMETEST_SOURCES ${DCOMPONENTS_TESTS})

add_subdirectory(dGameMessagesTests)
list(APPEND DGAMETEST_SOURCES ${DGAMEMESSAGES_TESTS})

add_subdirectory(dNetTests)
list(APPEND DGAMETEST_SOURCES ${DNET_TESTS})
add_subdirectory(dZoneManagerTests)
list(APPEND DGAMETEST_SOURCES ${DZONEMANAGER_TESTS})
add_subdirectory(dScriptsTests)
list(APPEND DGAMETEST_SOURCES ${DSCRIPTS_TESTS})

file(COPY ${GAMEMESSAGE_TESTBITSTREAMS} DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
file(COPY ${COMPONENT_TEST_DATA} DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

# Add the executable.  Remember to add all tests above this!
add_executable(dGameTests ${DGAMETEST_SOURCES})
target_include_directories(dGameTests PRIVATE "." "${PROJECT_SOURCE_DIR}/dChatServer" "${PROJECT_SOURCE_DIR}/dScripts" "${PROJECT_SOURCE_DIR}/dScripts/ai/LuaAI")
# Tests against the live CDClient look for it in the source tree's build folder
target_compile_definitions(dGameTests PRIVATE PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

if(APPLE)
	add_custom_target(dGameTestsLink
		${CMAKE_COMMAND} -E copy $<TARGET_FILE:MariaDB::ConnCpp> ${CMAKE_CURRENT_BINARY_DIR})

	add_dependencies(dGameTests dGameTestsLink)
endif()

# InstanceLimits.h
target_include_directories(dGameTests PRIVATE "${PROJECT_SOURCE_DIR}/dMasterServer")

# Local capture fixtures (tests/fixtures-local, never committed) are found from the source folder
target_compile_definitions(dGameTests PRIVATE DLU_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(dGameTests ${COMMON_LIBRARIES} sqlite3 GTest::gtest_main
	dGame dScripts dPhysics DetourCrowd DetourTileCache Detour Recast tinyxml2 dWorldServer dZoneManager dChatFilter dChatServer dNavigation bcrypt MD5 lua)

# Discover the tests
gtest_discover_tests(dGameTests)

# The member lists the capture viewer shows packets with are generated from the packet structs: fail when a struct
# changed without running the generator
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
	add_test(NAME PacketFieldsUpToDate COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/gen_game_message_fields.py --check)
endif()

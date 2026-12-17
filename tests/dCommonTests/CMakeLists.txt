set(DCOMMONTEST_SOURCES
	"AMFDeserializeTests.cpp"
	"TestTempDirTests.cpp"
	"Amf3Tests.cpp"
	"ToUnderlyingTests.cpp"
	"InstanceMigrationTests.cpp"
	"LiveUpdateTests.cpp"
	"OutdatedInstancesTests.cpp"
	"TestCDFeatureGatingTable.cpp"
	"TestLDFFormat.cpp"
	"TestNiPoint3.cpp"
	"TestEncoding.cpp"
	"TestGeneralUtils.cpp"
	"TestLUString.cpp"
	"TestLUWString.cpp"
	"TestBitStreamUtils.cpp"
	"MessageIdPinTests.cpp"
	"dCommonDependencies.cpp"
	"LxfmlTests.cpp"
	"MigrationSplitTests.cpp"
	"ConfigLayerTests.cpp"
	"AccountRulesTests.cpp"
	"VanityXmlTests.cpp"
	"EventPartsTests.cpp"
	"ScheduleRulesTests.cpp"
	"VanityEventsTests.cpp"
	"ZoneFileTests.cpp"
	"ClientZoneFilesTests.cpp"
	"ZoneScenesTests.cpp"
	"ProcessAndLimitsTests.cpp"
	"BindAddressTests.cpp"
	"ProcessFdTests.cpp"
	"TrafficStatsTests.cpp"
	"ProfilerTests.cpp"
	"Sd0Tests.cpp"
	"FdbReaderTests.cpp"
	"FdbSnapshotTests.cpp"
	"WorldFileWatchTests.cpp"
	"ChatFilterCoreTests.cpp"
	"BrickBoundsTests.cpp"
	"ZonePublishTests.cpp"
	"ZoneFilePackTests.cpp"
)

add_subdirectory(dEnumsTests)
list(APPEND DCOMMONTEST_SOURCES ${DENUMS_TESTS})

# Set our executable
add_executable(dCommonTests ${DCOMMONTEST_SOURCES})

# Needs to be in binary dir for ctest 
if(APPLE)
	add_custom_target(dCommonTestsLink
		${CMAKE_COMMAND} -E copy $<TARGET_FILE:MariaDB::ConnCpp> ${CMAKE_CURRENT_BINARY_DIR})

	add_dependencies(dCommonTests dCommonTestsLink)
endif()

# Link needed libraries
target_link_libraries(dCommonTests ${COMMON_LIBRARIES} MD5 GTest::gtest_main)
# SpareBackoff.h (header only)
target_include_directories(dCommonTests PRIVATE "${PROJECT_SOURCE_DIR}/dMasterServer")
# ChatFilterCore.h (header only)
target_include_directories(dCommonTests PRIVATE "${PROJECT_SOURCE_DIR}/dChatFilter")

# Copy test files to testing directory
add_subdirectory(TestBitStreams)
file(COPY ${TESTBITSTREAMS} DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
add_subdirectory(LxfmlTestFiles)
file(COPY ${LXFMLTESTFILES} DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

# VanityXmlTests reads the shipped vanity files
target_compile_definitions(dCommonTests PRIVATE DLU_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

# Discover the tests
# Client zone file tests read the clients in this folder (a local path, never committed); skipped when unset
set(DLU_CLIENTS_DIR "" CACHE PATH "Folder of LEGO Universe clients for the client file tests")
if(DLU_CLIENTS_DIR)
	gtest_discover_tests(dCommonTests PROPERTIES ENVIRONMENT "DLU_CLIENTS_DIR=${DLU_CLIENTS_DIR}")
else()
	gtest_discover_tests(dCommonTests)
endif()

set(DNETTESTS_SOURCES
	"RakNetBitStreamTests.cpp"
	"RakNetDataBlockEncryptorTests.cpp"
	"RakNetPeerTests.cpp"
	"RakNetReliabilityLayerTests.cpp"
	"RakNetSystemAddressTests.cpp"
)

# Set our executable
add_executable(dNetTests ${DNETTESTS_SOURCES})

# Link needed libraries
target_link_libraries(dNetTests raknet GTest::gtest_main)
if(NOT WIN32)
	target_link_libraries(dNetTests pthread)
endif()

# Discover the tests
gtest_discover_tests(dNetTests)

SET(DGAMEMESSAGES_TESTS
	"ActivityMessagesTests.cpp"
	"JetPackPadMessagesTests.cpp"
	"LauncherMessagesTests.cpp"
	"UntestedMessagesTests.cpp"
	"GameMessageShortPayloadTests.cpp"
	"BuildingMessagesTests.cpp"
	"CombatMessagesTests.cpp"
	"GameMessageTests.cpp"
	"GameMsgSplitTests.cpp"
	"ReceivedMsgTests.cpp"
	"EffectsMessagesTests.cpp"
	"InventoryMessagesTests.cpp"
	"MissionMessagesTests.cpp"
	"SetFlagServerOnlyTests.cpp"
	"PetMessagesTests.cpp"
	"PropertyMessagesTests.cpp"
	"RacingMessagesTests.cpp"
	"RemainingMessagesTests.cpp"
	"SkillMessagesTests.cpp"
	"UnSmashTests.cpp"
	"VendorMessagesTests.cpp"
	"LegacyGameMessageTests.cpp"
	"GameMessageDecoderTests.cpp"
	"HotPropertyMessageTests.cpp"
	"ClientMessagesTests.cpp"
	"LoadSequenceTests.cpp"
	"ChatRoutingTests.cpp"
	"InstanceLimitsTests.cpp"
	"TradeOfferTests.cpp"
	"VendorPricingTests.cpp"
	"SenderTargetTests.cpp"
	"SpawnerMessagesTests.cpp"
	"ClientMessageWalkTests.cpp")

# Get the folder name and prepend it to the files above
get_filename_component(thisFolderName ${CMAKE_CURRENT_SOURCE_DIR} NAME)
list(TRANSFORM DGAMEMESSAGES_TESTS PREPEND "${thisFolderName}/")

# Copy test files to testing directory
add_subdirectory(TestBitStreams)
list(TRANSFORM GAMEMESSAGE_TESTBITSTREAMS PREPEND "${thisFolderName}/")
set(GAMEMESSAGE_TESTBITSTREAMS ${GAMEMESSAGE_TESTBITSTREAMS} PARENT_SCOPE)

# Export to parent scope
set(DGAMEMESSAGES_TESTS ${DGAMEMESSAGES_TESTS} PARENT_SCOPE)

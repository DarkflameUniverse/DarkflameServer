set(DSCRIPTS_SOURCES_02_SERVER_MAP_NJHUB
	"BurningTile.cpp"
	"CatapultBaseServer.cpp"
	"CatapultBouncerServer.cpp"
	"CavePrisonCage.cpp"
	"EarthTransPillars.cpp"
	"EnemySkeletonSpawner.cpp"
	"FallingTile.cpp"
	"FireTransRocks.cpp"
	"FireTransRocksManager.cpp"
	"FlameJetServer.cpp"
	"LightningOrbServer.cpp"
	"ImaginationShrineServer.cpp"
	"Lieutenant.cpp"
	"MonCoreNookDoors.cpp"
	"MonCoreSmashableDoors.cpp"
	"NjColeNPC.cpp"
	"NjDragonEmblemChestServer.cpp"
	"NjEarthDragonPetServer.cpp"
	"NjEarthPetServer.cpp"
	"NjLightningPetServer.cpp"
	"NjGarmadonCelebration.cpp"
	"NjJayMissionItems.cpp"
	"NjNPCMissionSpinjitzuServer.cpp"
	"NjNyaMissionitems.cpp"
	"OldManNPC.cpp"
	"NjScrollChestServer.cpp"
	"NjWuNPC.cpp"
	"RainOfArrows.cpp")

add_subdirectory(boss_instance)

foreach(file ${DSCRIPTS_SOURCES_02_SERVER_MAP_NJHUB_BOSS_INSTANCE})
	set(DSCRIPTS_SOURCES_02_SERVER_MAP_NJHUB ${DSCRIPTS_SOURCES_02_SERVER_MAP_NJHUB} "boss_instance/${file}")
endforeach()

add_library(dScriptsServerMapNJHub OBJECT ${DSCRIPTS_SOURCES_02_SERVER_MAP_NJHUB})
target_include_directories(dScriptsServerMapNJHub PUBLIC "." "boss_instance")
target_link_libraries(dScriptsServerMapNJHub
	dScriptsServerPets 
	dScriptsServerMapAM
	dScriptsServerMapGeneral
)
target_precompile_headers(dScriptsServerMapNJHub REUSE_FROM dScriptsBase)

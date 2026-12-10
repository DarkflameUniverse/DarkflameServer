set(DSCRIPTS_SOURCES_02_SERVER_MAP_GENERAL
	"BankInteractServer.cpp"
	"BaseInteractDropLootServer.cpp"
	"Binoculars.cpp"
	"BossGarmadonTornado.cpp"
	"BossManagerServer.cpp"
	"DoorIndicatorServer.cpp"
	"ElementalChestsServer.cpp"
	"EnemyClearThreat.cpp"
	"EventCounterUtil.cpp"
	"ExplodingAsset.cpp"
	"FireTempleCinematics.cpp"
	"FrictionVolumeServer.cpp"
	"ForceVolumeServer.cpp"
	"GrowingFlower.cpp"
	"ImaginationBackpackHealServer.cpp"
	"KillCounterUtil.cpp"
	"MailBoxServer.cpp"
	"NjRailSwitch.cpp"
	"PetDigServer.cpp"
	"PropertyDevice.cpp"
	"PropertyPlatform.cpp"
	"QbEnemyStunner.cpp"
	"QbSpawner.cpp"
	"SimpleMoverSwitch.cpp"
	"SimpleOnceOnlyMoverSpinnerEvent.cpp"
	"PoiMission.cpp"
	"SpinnersVol.cpp"
	"StoryBoxInteractServer.cpp"
	"TokenConsoleServer.cpp"
	"TouchMissionUpdateServer.cpp"
	"VisToggleNotifierServer.cpp"
	"NTNaomiDirtServer.cpp"
	"WavesManagerServer.cpp"
	"WishingWellServer.cpp"
	"ZoneFireTempleServer.cpp")

add_subdirectory(Ninjago)

foreach(file ${DSCRIPTS_SOURCES_02_SERVER_MAP_GENERAL_NINJAGO})
	set(DSCRIPTS_SOURCES_02_SERVER_MAP_GENERAL ${DSCRIPTS_SOURCES_02_SERVER_MAP_GENERAL} "Ninjago/${file}")
endforeach()

add_library(dScriptsServerMapGeneral OBJECT ${DSCRIPTS_SOURCES_02_SERVER_MAP_GENERAL})
target_include_directories(dScriptsServerMapGeneral PUBLIC "." "Ninjago")
target_precompile_headers(dScriptsServerMapGeneral REUSE_FROM dScriptsBase)

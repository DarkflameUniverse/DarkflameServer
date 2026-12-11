set(DSCRIPTS_SOURCES_AI_MINIGAME)

add_subdirectory(SG_GF)

foreach(file ${DSCRIPTS_SOURCES_AI_MINIGAME_SG_GF})
	set(DSCRIPTS_SOURCES_AI_MINIGAME ${DSCRIPTS_SOURCES_AI_MINIGAME} "SG_GF/${file}")
endforeach()

add_subdirectory(SG_AG)

foreach(file ${DSCRIPTS_SOURCES_AI_MINIGAME_SG_AG})
	set(DSCRIPTS_SOURCES_AI_MINIGAME ${DSCRIPTS_SOURCES_AI_MINIGAME} "SG_AG/${file}")
endforeach()

add_subdirectory(ShootingGallery)

foreach(file ${DSCRIPTS_SOURCES_AI_MINIGAME_SHOOTING_GALLERY})
	set(DSCRIPTS_SOURCES_AI_MINIGAME ${DSCRIPTS_SOURCES_AI_MINIGAME} "ShootingGallery/${file}")
endforeach()

add_subdirectory(CastleDefense)

foreach(file ${DSCRIPTS_SOURCES_AI_MINIGAME_CASTLE_DEFENSE})
	set(DSCRIPTS_SOURCES_AI_MINIGAME ${DSCRIPTS_SOURCES_AI_MINIGAME} "CastleDefense/${file}")
endforeach()

add_subdirectory(Objects)

foreach(file ${DSCRIPTS_SOURCES_AI_MINIGAME_OBJECTS})
	set(DSCRIPTS_SOURCES_AI_MINIGAME ${DSCRIPTS_SOURCES_AI_MINIGAME} "Objects/${file}")
endforeach()

add_library(dScriptsAiMinigame OBJECT ${DSCRIPTS_SOURCES_AI_MINIGAME})
target_include_directories(dScriptsAiMinigame PUBLIC "." "Objects" "SG_AG" "SG_GF" "SG_GF/SERVER" "ShootingGallery" "CastleDefense")
target_precompile_headers(dScriptsAiMinigame REUSE_FROM dScriptsBase)

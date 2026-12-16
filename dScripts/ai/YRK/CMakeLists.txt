set(DSCRIPTS_SOURCES_AI_YRK
	"YrkNpcOnTimer.cpp"
	"NpDirtDropObject.cpp")

add_library(dScriptsAiYRK OBJECT ${DSCRIPTS_SOURCES_AI_YRK})
target_include_directories(dScriptsAiYRK PUBLIC ".")
target_precompile_headers(dScriptsAiYRK REUSE_FROM dScriptsBase)

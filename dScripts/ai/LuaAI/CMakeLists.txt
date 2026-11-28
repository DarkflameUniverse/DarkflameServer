set(DSCRIPTS_SOURCES_AI_LUAAI
	"LuaAICombat.cpp"
	"LuaAIMachine.cpp"
	"LuaAIMovement.cpp"
	"LuaAIScript.cpp"
	"LuaAIWayPoints.cpp")

add_library(dScriptsAiLuaAI OBJECT ${DSCRIPTS_SOURCES_AI_LUAAI})
target_include_directories(dScriptsAiLuaAI PUBLIC ".")
target_precompile_headers(dScriptsAiLuaAI REUSE_FROM dScriptsBase)

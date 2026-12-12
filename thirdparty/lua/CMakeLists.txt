# Lua 5.1.5 (MIT, see LICENSE), DLU's own copy. Compiled as C++ so a Lua error unwinding through
# C++ code runs destructors. Numbers are floats (luaconf.h). Changes are listed in DLU_CHANGES.md.
file(GLOB LUA_SOURCES LIST_DIRECTORIES false "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")

set_source_files_properties(${LUA_SOURCES} PROPERTIES LANGUAGE CXX)
add_library(lua STATIC ${LUA_SOURCES})
set_target_properties(lua PROPERTIES LINKER_LANGUAGE CXX)
target_include_directories(lua PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

if(UNIX)
	# os.tmpname is never exposed to scripts; this only avoids the tmpnam link warning
	target_compile_definitions(lua PRIVATE LUA_USE_MKSTEMP)
	target_link_libraries(lua PRIVATE m)
endif()

if(MSVC)
	target_compile_options(lua PRIVATE "/w" "/TP")
else()
	target_compile_options(lua PRIVATE "-w")
endif()

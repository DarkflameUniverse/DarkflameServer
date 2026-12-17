set(DNAVIGATION_SOURCES "dNavMesh.cpp"
	"dNavTileCache.cpp"
	"dNavFootprints.cpp"
	# The tile cache layers are compressed with FastLZ (MIT), kept with Recast's demo
	"${PROJECT_SOURCE_DIR}/thirdparty/recastnavigation/RecastDemo/Contrib/fastlz/fastlz.c")

add_library(dNavigation OBJECT ${DNAVIGATION_SOURCES})
target_include_directories(dNavigation PUBLIC "."
	PRIVATE
	"${PROJECT_SOURCE_DIR}/dZoneManager"
	"${PROJECT_SOURCE_DIR}/dGame"
	"${PROJECT_SOURCE_DIR}/dGame/dEnums" # via Entity.h
	"${PROJECT_SOURCE_DIR}/dGame/dEntity"
	"${PROJECT_SOURCE_DIR}/dNavigation/dTerrain" # via dNavMesh.cpp
	"${PROJECT_SOURCE_DIR}/thirdparty/recastnavigation/RecastDemo/Contrib/fastlz"
)
target_link_libraries(dNavigation PRIVATE DetourCrowd DetourTileCache Detour Recast dCommon sqlite3)

# Recast and Detour are built without RTTI: the tile cache's allocator, compressor and mesh process derive from their
# classes, so they are built without it too
if(NOT MSVC)
	set_source_files_properties("dNavTileCache.cpp" PROPERTIES COMPILE_OPTIONS "-fno-rtti")
endif()

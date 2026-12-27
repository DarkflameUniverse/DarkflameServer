set(DUGCSERVER_SOURCES
	"UgcFileServer.cpp"
)

add_library(dUgcServer ${DUGCSERVER_SOURCES})
target_include_directories(dUgcServer PUBLIC ".")
target_link_libraries(dUgcServer ${COMMON_LIBRARIES} dWeb)

add_executable(UgcServer "UgcServer.cpp")
target_include_directories(UgcServer PRIVATE "${PROJECT_SOURCE_DIR}/dServer")
target_compile_definitions(UgcServer PRIVATE PROJECT_VERSION="\"${PROJECT_VERSION}\"")
target_link_libraries(UgcServer ${COMMON_LIBRARIES} dUgcServer dServer dWeb mongoose)

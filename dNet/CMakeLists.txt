set(DNET_SOURCES "AuthPackets.cpp"
	"CommonPackets.cpp"
	"BitStreamUtils.cpp"
	"ChatPackets.cpp"
	"ClientSysInfo.cpp"
	"ClientPackets.cpp"
	"dServer.cpp"
	"MailInfo.cpp"
	"MasterPackets.cpp"
	"PacketCapture.cpp"
	"PacketDecoder.cpp"
	"CaptureTools.cpp"
	"Stamps.cpp"
	"WorldPackets.cpp"
	"WorldRoutePacket.cpp"
	"ZoneInstanceManager.cpp")

add_library(dNet STATIC ${DNET_SOURCES})
target_link_libraries(dNet PRIVATE bcrypt MD5 glm::glm)
target_include_directories(dNet PRIVATE
	"${PROJECT_SOURCE_DIR}/dCommon"
	"${PROJECT_SOURCE_DIR}/dCommon/dEnums"

	"${PROJECT_SOURCE_DIR}/dZoneManager"

	"${PROJECT_SOURCE_DIR}/dDatabase/CDClientDatabase"
	"${PROJECT_SOURCE_DIR}/dDatabase/CDClientDatabase/CDClientTables"
	"${PROJECT_SOURCE_DIR}/dDatabase/GameDatabase"
	"${PROJECT_SOURCE_DIR}/dDatabase/GameDatabase/ITables"

	"${PROJECT_SOURCE_DIR}/dGame" # UserManager.h
	"${PROJECT_SOURCE_DIR}/dGame/dEnums" # via the game headers
	${DLU_COMPONENT_INCLUDE_DIRS}
	"${PROJECT_SOURCE_DIR}/dGame/dEntity" # via dZoneManager
	"${PROJECT_SOURCE_DIR}/dGame/dGameMessages" # GameMessages.h
	"${PROJECT_SOURCE_DIR}/dGame/dInventory" # via PossessableComponent.h
	"${PROJECT_SOURCE_DIR}/dGame/dUtilities" # via Item.h
	"${PROJECT_SOURCE_DIR}/dScripts" # transitive through components
)

#pragma once
#include <cstdint>

namespace MessageType {
	enum class Master : uint32_t {
		REQUEST_ZONE_TRANSFER = 1,
		REQUEST_ZONE_TRANSFER_RESPONSE,
		SERVER_INFO,
		REQUEST_SESSION_KEY,
		SET_SESSION_KEY,
		SESSION_KEY_RESPONSE,
		PLAYER_ADDED,
		PLAYER_REMOVED,

		CREATE_PRIVATE_ZONE,
		REQUEST_PRIVATE_ZONE,

		WORLD_READY,
		PREP_ZONE,

		SHUTDOWN,
		SHUTDOWN_RESPONSE,
		SHUTDOWN_IMMEDIATE,

		SHUTDOWN_UNIVERSE,

		AFFIRM_TRANSFER_REQUEST,
		AFFIRM_TRANSFER_RESPONSE,

		NEW_SESSION_ALERT,

		// A world was asked for the icon of a blueprint that has none: the master makes it if it can
		UGC_ICON_REQUEST,

		// The master's answer to UGC_ICON_REQUEST: whether the blueprint's icon was made
		UGC_ICON_RESPONSE,

		// The UGC server tells the master every second that it still runs, and whether it serves icons
		UGC_SERVER_HEARTBEAT,

		// The master tells the worlds whether the UGC server serves icons: no client is sent to download one while it doesn't
		UGC_SERVER_STATUS
	};
}

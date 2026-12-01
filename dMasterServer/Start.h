#pragma once
#include "dCommonVars.h"

uint32_t StartAuthServer();
uint32_t StartChatServer();
uint32_t StartDashboardServer();
uint32_t StartUgcServer();
// launchPlayers: the player count of the match the instance is for (0: none), passed as -launchplayers
uint32_t StartWorldServer(LWOMAPID mapID, uint16_t port, LWOINSTANCEID lastInstanceID, int maxPlayers, LWOCLONEID cloneID, uint32_t launchPlayers = 0);

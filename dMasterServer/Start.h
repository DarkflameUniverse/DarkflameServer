#pragma once
#include "dCommonVars.h"

uint32_t StartAuthServer();
uint32_t StartChatServer();
/**
 * Starts the UGC server, stopping the one started before it if it still runs
 * @return Its process ID, or 0 when it could not be started
 */
uint32_t StartUgcServer();

// Stops the UGC server started last, such as when it stopped responding. ReapStoppedServers then reports it stopped.
void StopUgcServer();

/**
 * Reaps the servers that stopped, so none are left as zombies
 * @return Whether the UGC server started last is one of them
 */
bool ReapStoppedServers();
uint32_t StartWorldServer(LWOMAPID mapID, uint16_t port, LWOINSTANCEID lastInstanceID, int maxPlayers, LWOCLONEID cloneID);

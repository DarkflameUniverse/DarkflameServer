#ifndef CHATSERVERLINK_H
#define CHATSERVERLINK_H

#include "PacketPriority.h"

#include <functional>

struct LUBitStream;

// A world's connection to the chat server
namespace ChatServerLink {
	// World -> chat: sends msg (a ChatPackets struct) over the world's chat connection
	void Send(const LUBitStream& msg, PacketPriority priority = SYSTEM_PRIORITY, PacketReliability reliability = RELIABLE);

	// Tests: called with every message Send is given, before the connection is looked at (none: nothing is called)
	void SetObserver(std::function<void(const LUBitStream&)> observer);

	// Counts a packet the world received from chat in its traffic diagnostics (TrafficStats, as another server's)
	void CountReceived(const unsigned char* data, unsigned int length);
}

#endif // CHATSERVERLINK_H

/*
 * Darkflame Universe
 * Copyright 2018
 */

#ifndef GAMEMESSAGEHANDLER_H
#define GAMEMESSAGEHANDLER_H

#include "RakNetTypes.h"
#include "dCommonVars.h"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <unordered_map>
#include <chrono>
#include "BitStream.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "Logger.h"
#include "GameMessages.h"
#include "CDClientDatabase.h"
#include "MessageType/Game.h"

namespace GameMessageHandler {
	void HandleMessage(RakNet::BitStream& inStream, const SystemAddress& sysAddr, LWOOBJID objectID, MessageType::Game messageID);

	// A new, empty typed struct for a message a client sends, or nullptr when the server reads it inline (capture
	// fixtures read recorded messages with it)
	std::unique_ptr<GameMessages::NetGameMsg> CreateReceived(MessageType::Game messageID);

	// Hands a message read with CreateReceived(messageID) to the handlers of entity; nothing for a message that is read and dropped
	void DeliverReceived(MessageType::Game messageID, GameMessages::NetGameMsg& msg, Entity& entity, const SystemAddress& sysAddr);

	// The object a client's message is for: the entity it names, or, for a BuildExitConfirmation naming no entity
	// (the thinking hat item), the client's player. nullptr when there is none.
	Entity* GetClientTarget(LWOOBJID objectID, MessageType::Game messageID, Entity* player);

	// Whether a client may send messageID only for its own player or the object that player possesses
	bool IsForOwnPlayer(MessageType::Game messageID);

	// Whether the client playing player (nullptr: none) may send messageID to target
	bool SenderMayTarget(MessageType::Game messageID, const Entity* player, const Entity& target);

	// Whether a note about an ignored message from sysAddr is due at now: the first one, then at most one every
	// kIgnoredNoteInterval per address. heldBack is set to how many were not noted since the last note.
	constexpr std::chrono::seconds kIgnoredNoteInterval{ 10 };
	bool IgnoredNoteDue(const SystemAddress& sysAddr, std::chrono::steady_clock::time_point now, uint32_t& heldBack);
};

#endif // GAMEMESSAGEHANDLER_H

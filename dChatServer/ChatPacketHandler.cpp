#include "ChatPacketHandler.h"

#include <algorithm>
#include "ChatGuilds.h"
#include "GuildManager.h"
#include "PlayerContainer.h"
#include "Database.h"
#include <ctime>
#include <vector>
#include "BitStreamUtils.h"
#include "Game.h"
#include "dServer.h"
#include "GeneralUtils.h"
#include "Logger.h"
#include "eAddFriendResponseCode.h"
#include "eAddFriendResponseType.h"
#include "RakString.h"
#include "dConfig.h"
#include "eObjectBits.h"
#include "ServiceType.h"
#include "MessageType/Chat.h"
#include "MessageType/Client.h"
#include "MessageType/Game.h"
#include "StringifiedEnum.h"
#include "eGameMasterLevel.h"
#include "ChatPackets.h"
#include "TeamContainer.h"
#include "MinimumChatMode.h"
#include "dChatFilter.h"

void ChatPacketHandler::SendRouted(const LWOOBJID target, const SystemAddress& world, const LUBitStream& msg, const bool broadcast) {
	ChatPackets::WorldRoutePacket route;
	route.targetID = target;
	route.routed = &msg;

	RakNet::BitStream bitStream;
	route.WritePacket(bitStream);
	Game::server->Send(bitStream, world, broadcast);
}

void ChatPacketHandler::SendTo(const PlayerData& receiver, const LUBitStream& msg) {
	SendRouted(receiver.playerID, receiver.worldServerSysAddr, msg);
}

void ChatPacketHandler::LoadFriends(PlayerData& player) {
	player.friends.clear();
	player.countOfBestFriends = 0;
	for (const auto& friendData : Database::Get()->GetFriendsList(player.playerID)) {
		FriendData fd;
		fd.isFTP = false;
		fd.friendID = friendData.friendID;
		GeneralUtils::SetBit(fd.friendID, eObjectBits::CHARACTER);
		fd.isBestFriend = friendData.isBestFriend;
		if (fd.isBestFriend) player.countOfBestFriends += 1;
		fd.friendName = friendData.friendName;
		const auto& online = Game::playerContainer.GetPlayerData(fd.friendID);
		fd.isOnline = static_cast<bool>(online);
		fd.zoneID = online ? online.zoneID : LWOZONEID();
		player.friends.push_back(fd);
	}
}

void ChatPacketHandler::HandleFriendlistRequest(const ChatPackets::GetFriendsList& request, const SystemAddress& sysAddr) {
	//Get from the packet which player we want to do something with:
	const LWOOBJID playerID = request.playerID;

	auto& player = Game::playerContainer.GetPlayerDataMutable(playerID);
	if (!player) return;

	auto friendsList = Database::Get()->GetFriendsList(playerID);
	for (const auto& friendData : friendsList) {
		FriendData fd;
		fd.isFTP = false; // not a thing in DLU
		fd.friendID = friendData.friendID;
		GeneralUtils::SetBit(fd.friendID, eObjectBits::CHARACTER);

		fd.isBestFriend = friendData.isBestFriend; //0 = friends, 1 = left_requested, 2 = right_requested, 3 = both_accepted - are now bffs
		if (fd.isBestFriend) player.countOfBestFriends += 1;
		fd.friendName = friendData.friendName;

		//Now check if they're online:
		const auto& fr = Game::playerContainer.GetPlayerData(fd.friendID);

		if (fr) {
			fd.isOnline = true;
			fd.zoneID = fr.zoneID;

			//Since this friend is online, we need to update them on the fact that we've just logged in:
			if (player.isLogin) SendTo(fr, ClientPackets::UpdateFriendNotify(1, player.playerName, player.zoneID, fr.zoneID.GetCloneID(), fd.isBestFriend));
		} else {
			fd.isOnline = false;
			fd.zoneID = LWOZONEID();
		}

		player.friends.push_back(fd);
	}

	//Now, we need to send the friendlist to the server they came from:
	ClientPackets::GetFriendsListResponse response;
	response.friends = player.friends;
	SendRouted(playerID, player.worldServerSysAddr, response);
}

void ChatPacketHandler::HandleFriendRequest(const ChatPackets::AddFriendRequest& request, const SystemAddress& sysAddr) {
	const LWOOBJID requestorPlayerID = request.playerID;
	const char isBestFriendRequest = request.isBestFriendRequest;

	auto playerName = request.friendName.GetAsString();

	auto& requestor = Game::playerContainer.GetPlayerDataMutable(requestorPlayerID);
	if (!requestor) {
		LOG("No requestor player %llu sent to %s found.", requestorPlayerID, playerName.c_str());
		return;
	}

	// you cannot friend yourself
	if (requestor.playerName == playerName) {
		SendTo(requestor, ClientPackets::AddFriendResponse(eAddFriendResponseType::GENERALERROR, requestor.playerName, requestor.playerID, requestor.zoneID, requestor.IsOnline()));
		return;
	};

	// Intentional copy
	PlayerData requestee = Game::playerContainer.GetPlayerData(playerName);

	// Check if player is online first
	if (isBestFriendRequest && !requestee) {
		for (auto& friendDataCandidate : requestor.friends) {
			if (friendDataCandidate.friendName != playerName) continue;
			// Setup the needed info since you can add a best friend offline.
			requestee.playerID = friendDataCandidate.friendID;
			requestee.playerName = friendDataCandidate.friendName;
			requestee.zoneID = LWOZONEID();

			FriendData requesteeFriendData{};
			requesteeFriendData.friendID = requestor.playerID;
			requesteeFriendData.friendName = requestor.playerName;
			requesteeFriendData.isFTP = false;
			requesteeFriendData.isOnline = false;
			requesteeFriendData.zoneID = requestor.zoneID;
			requestee.friends.push_back(requesteeFriendData);
			requestee.worldServerSysAddr = UNASSIGNED_SYSTEM_ADDRESS;
			break;
		}
	}

	// If at this point we dont have a target, then they arent online and we cant send the request.
	// Send the response code that corresponds to what the error is.
	if (!requestee) {
		requestee.playerName = playerName;
		auto responseType = Database::Get()->GetCharacterInfo(playerName)
			? eAddFriendResponseType::NOTONLINE
			: eAddFriendResponseType::INVALIDCHARACTER;

		SendTo(requestor, ClientPackets::AddFriendResponse(responseType, requestee.playerName, requestee.playerID, requestee.zoneID, requestee.IsOnline()));
		return;
	}

	// Prevent GM friend spam
	// If the player we are trying to be friends with is not a civilian and we are a civilian, abort the process
	if (requestee.gmLevel > eGameMasterLevel::CIVILIAN && requestor.gmLevel == eGameMasterLevel::CIVILIAN) {
		SendTo(requestor, ClientPackets::AddFriendResponse(eAddFriendResponseType::MYTHRAN, requestee.playerName, requestee.playerID, requestee.zoneID, requestee.IsOnline()));
		return;
	}

	if (isBestFriendRequest) {

		uint8_t oldBestFriendStatus{};
		uint8_t bestFriendStatus{};
		auto bestFriendInfo = Database::Get()->GetBestFriendStatus(requestorPlayerID, requestee.playerID);
		if (bestFriendInfo) {
			// Get the IDs
			LWOOBJID queryPlayerID = bestFriendInfo->playerCharacterId;
			LWOOBJID queryFriendID = bestFriendInfo->friendCharacterId;
			oldBestFriendStatus = bestFriendInfo->bestFriendStatus;
			bestFriendStatus = oldBestFriendStatus;

			// Set the bits
			GeneralUtils::SetBit(queryPlayerID, eObjectBits::CHARACTER);
			GeneralUtils::SetBit(queryFriendID, eObjectBits::CHARACTER);

			// Since this player can either be the friend of someone else or be friends with someone else
			// their column in the database determines what bit gets set.  When the value hits 3, they
			// are now best friends with the other player.
			if (queryPlayerID == requestorPlayerID) {
				bestFriendStatus |= 1ULL << 0;
			} else {
				bestFriendStatus |= 1ULL << 1;
			}
		}

		// Only do updates if there was a change in the bff status.
		if (oldBestFriendStatus != bestFriendStatus) {
			auto maxBestFriends = Game::playerContainer.GetMaxNumberOfBestFriends();
			if (requestee.countOfBestFriends >= maxBestFriends || requestor.countOfBestFriends >= maxBestFriends) {
				if (requestee.countOfBestFriends >= maxBestFriends) {
					SendTo(requestor, ClientPackets::AddFriendResponse(eAddFriendResponseType::THEIRFRIENDLISTFULL, requestee.playerName, requestee.playerID, requestee.zoneID, requestee.IsOnline(), false));
				}
				if (requestor.countOfBestFriends >= maxBestFriends) {
					SendTo(requestor, ClientPackets::AddFriendResponse(eAddFriendResponseType::YOURFRIENDSLISTFULL, requestee.playerName, requestee.playerID, requestee.zoneID, requestee.IsOnline(), false));
				}
			} else {
				// Then update the database with this new info.
				Database::Get()->SetBestFriendStatus(requestorPlayerID, requestee.playerID, bestFriendStatus);
				// Sent the best friend update here if the value is 3
				if (bestFriendStatus == 3U) {
					if (requestee.worldServerSysAddr != UNASSIGNED_SYSTEM_ADDRESS) SendTo(requestee, ClientPackets::AddFriendResponse(eAddFriendResponseType::ACCEPTED, requestor.playerName, requestor.playerID, requestor.zoneID, requestor.IsOnline(), false, true));
					if (requestor.worldServerSysAddr != UNASSIGNED_SYSTEM_ADDRESS) SendTo(requestor, ClientPackets::AddFriendResponse(eAddFriendResponseType::ACCEPTED, requestee.playerName, requestee.playerID, requestee.zoneID, requestee.IsOnline(), false, true));

					for (auto& friendData : requestor.friends) {
						if (friendData.friendID == requestee.playerID) {
							friendData.isBestFriend = true;
						}
					}
					requestor.countOfBestFriends += 1;

					auto& toModify = Game::playerContainer.GetPlayerDataMutable(playerName);
					if (toModify) {
						for (auto& friendData : toModify.friends) {
							if (friendData.friendID == requestor.playerID) {
								friendData.isBestFriend = true;
							}
						}
						toModify.countOfBestFriends += 1;
					}
				}
			}
		} else {
			if (requestor.worldServerSysAddr != UNASSIGNED_SYSTEM_ADDRESS) SendTo(requestor, ClientPackets::AddFriendResponse(eAddFriendResponseType::WAITINGAPPROVAL, requestee.playerName, requestee.playerID, requestee.zoneID, requestee.IsOnline(), true, true));
		}
	} else {
		auto maxFriends = Game::playerContainer.GetMaxNumberOfFriends();
		if (requestee.friends.size() >= maxFriends) {
			SendTo(requestor, ClientPackets::AddFriendResponse(eAddFriendResponseType::THEIRFRIENDLISTFULL, requestee.playerName, requestee.playerID, requestee.zoneID, requestee.IsOnline(), false));
		} else if (requestor.friends.size() >= maxFriends) {
			SendTo(requestor, ClientPackets::AddFriendResponse(eAddFriendResponseType::YOURFRIENDSLISTFULL, requestee.playerName, requestee.playerID, requestee.zoneID, requestee.IsOnline(), false));
		} else {
			// Do not send this if we are requesting to be a best friend.
			// Not to someone who has them as a friend already: the requestor hears that instead
			const auto alreadyFriend = std::ranges::find(requestee.friends, requestor.playerID, &FriendData::friendID);
			if (alreadyFriend != requestee.friends.end()) {
				SendTo(requestor, ClientPackets::AddFriendResponse(eAddFriendResponseType::ALREADYFRIEND, requestee.playerName, requestee.playerID, requestee.zoneID, requestee.IsOnline(), alreadyFriend->isBestFriend));
			} else {
				SendTo(requestee, ClientPackets::AddFriendRequest(LUWString(requestor.playerName)));
			}
		}
	}
}

void ChatPacketHandler::HandleFriendResponse(const ChatPackets::AddFriendResponse& response, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = response.playerID;
	const eAddFriendResponseCode clientResponseCode = response.responseCode;
	const LUWString& friendName = response.friendName;

	//Now to try and find both of these:
	auto& requestor = Game::playerContainer.GetPlayerDataMutable(playerID);
	auto& requestee = Game::playerContainer.GetPlayerDataMutable(friendName.GetAsString());
	if (!requestor || !requestee) return;

	eAddFriendResponseType serverResponseCode{};
	uint8_t isAlreadyBestFriends = 0U;
	// We need to convert this response code to one we can actually send back to the client.
	switch (clientResponseCode) {
	case eAddFriendResponseCode::ACCEPTED:
		serverResponseCode = eAddFriendResponseType::ACCEPTED;
		break;
	case eAddFriendResponseCode::BUSY:
		serverResponseCode = eAddFriendResponseType::BUSY;
		break;
	case eAddFriendResponseCode::CANCELLED:
		serverResponseCode = eAddFriendResponseType::CANCELLED;
		break;
	case eAddFriendResponseCode::REJECTED:
		serverResponseCode = eAddFriendResponseType::DECLINED;
		break;
	}

	// Now that we have handled the base cases, we need to check the other cases.
	if (serverResponseCode == eAddFriendResponseType::ACCEPTED) {
		for (const auto& friendData : requestor.friends) {
			if (friendData.friendID == requestee.playerID) {
				serverResponseCode = eAddFriendResponseType::ALREADYFRIEND;
				if (friendData.isBestFriend) {
					isAlreadyBestFriends = 1U;
				}
			}
		}
	}

	// This message is NOT sent for best friends and is handled differently for those requests.
	if (serverResponseCode == eAddFriendResponseType::ACCEPTED) {
		// Add the each player to the others friend list.
		auto& requestorData = requestee.friends.emplace_back();
		requestorData.zoneID = requestor.zoneID;
		requestorData.friendID = requestor.playerID;
		requestorData.friendName = requestor.playerName;
		requestorData.isBestFriend = false;
		requestorData.isFTP = false;
		requestorData.isOnline = true;

		auto& requesteeData = requestor.friends.emplace_back();
		requesteeData.zoneID = requestee.zoneID;
		requesteeData.friendID = requestee.playerID;
		requesteeData.friendName = requestee.playerName;
		requesteeData.isBestFriend = false;
		requesteeData.isFTP = false;
		requesteeData.isOnline = true;

		Database::Get()->AddFriend(requestor.playerID, requestee.playerID);
	}

	if (serverResponseCode != eAddFriendResponseType::DECLINED) SendTo(requestor, ClientPackets::AddFriendResponse(serverResponseCode, requestee.playerName, requestee.playerID, requestee.zoneID, requestee.IsOnline(), isAlreadyBestFriends));
	if (serverResponseCode != eAddFriendResponseType::ALREADYFRIEND) SendTo(requestee, ClientPackets::AddFriendResponse(serverResponseCode, requestor.playerName, requestor.playerID, requestor.zoneID, requestor.IsOnline(), isAlreadyBestFriends));
}

void ChatPacketHandler::HandleRemoveFriend(const ChatPackets::RemoveFriend& request, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = request.playerID;
	auto friendName = request.friendName.GetAsString();

	//we'll have to query the db here to find the user, since you can delete them while they're offline.
	//First, we need to find their ID:
	LWOOBJID friendID = 0;
	auto friendIdResult = Database::Get()->GetCharacterInfo(friendName);
	if (friendIdResult) {
		friendID = friendIdResult->id;
	}

	// Convert friendID to LWOOBJID
	GeneralUtils::SetBit(friendID, eObjectBits::CHARACTER);

	Database::Get()->RemoveFriend(playerID, friendID);

	//Now, we need to send an update to notify the sender (and possibly, receiver) that their friendship has been ended:
	auto& goonA = Game::playerContainer.GetPlayerDataMutable(playerID);
	if (goonA) {
		// Remove the friend from our list of friends
		for (auto friendData = goonA.friends.cbegin(); friendData != goonA.friends.cend(); friendData++) {
			if (friendData->friendID == friendID) {
				if (friendData->isBestFriend) --goonA.countOfBestFriends;
				goonA.friends.erase(friendData);
				break;
			}
		}
		SendTo(goonA, ClientPackets::RemoveFriendResponse(true, friendName));
	}

	auto& goonB = Game::playerContainer.GetPlayerDataMutable(friendID);
	if (!goonB) return;

	// Do it again for other person
	for (auto friendData = goonB.friends.cbegin(); friendData != goonB.friends.cend(); friendData++) {
		if (friendData->friendID == playerID) {
			if (friendData->isBestFriend) --goonB.countOfBestFriends;
			goonB.friends.erase(friendData);
			break;
		}
	}

	std::string goonAName = GeneralUtils::UTF16ToWTF8(Game::playerContainer.GetName(playerID));
	SendTo(goonB, ClientPackets::RemoveFriendResponse(true, goonAName));
}

void ChatPacketHandler::HandleGMLevelUpdate(const ChatPackets::GMLevelUpdate& update, const SystemAddress& sysAddr) {
	auto& player = Game::playerContainer.GetPlayerDataMutable(update.playerID);
	if (!player) return;
	player.gmLevel = update.gmLevel;
}


void ChatPacketHandler::HandleRequestMinimumChatMode(const ChatPackets::RequestMinimumChatMode& request, const SystemAddress& sysAddr) {
	const auto& sender = Game::playerContainer.GetPlayerData(request.playerID);
	if (!sender) return;

	// Everyone on the team who is online reads team chat; without a team only the sender does
	std::vector<eGameMasterLevel> readers{ sender.gmLevel };
	if (const auto* const team = TeamContainer::GetTeam(sender.playerID)) {
		for (const auto memberID : team->memberIDs) {
			const auto& member = Game::playerContainer.GetPlayerData(memberID);
			if (member && member.playerID != sender.playerID) readers.push_back(member.gmLevel);
		}
	}

	ClientPackets::MinimumChatModeResponse response;
	response.chatMode = MinimumChatMode::Of(readers);
	response.chatChannel = request.chatChannel;
	SendRouted(sender.playerID, sender.worldServerSysAddr, response);
}

void ChatPacketHandler::HandleRequestMinimumChatModePrivate(const ChatPackets::RequestMinimumChatModePrivate& request, const SystemAddress& sysAddr) {
	const auto& sender = Game::playerContainer.GetPlayerData(request.playerID);
	if (!sender) return;

	const auto& recipient = Game::playerContainer.GetPlayerData(request.recipientName.GetAsString());
	std::vector<eGameMasterLevel> readers{ sender.gmLevel };
	if (recipient) readers.push_back(recipient.gmLevel);

	ClientPackets::MinimumChatModeResponsePrivate response;
	response.chatMode = MinimumChatMode::Of(readers);
	response.chatChannel = request.chatChannel;
	response.recipientName = request.recipientName;
	response.recipientGMLevel = recipient ? static_cast<uint8_t>(recipient.gmLevel) : 0;
	SendRouted(sender.playerID, sender.worldServerSysAddr, response);
}

void ChatPacketHandler::HandleWho(const ChatPackets::FindPlayerRequest& request, const SystemAddress& sysAddr) {

	const auto& sender = Game::playerContainer.GetPlayerData(request.requestor);
	if (!sender) return;

	const auto& player = Game::playerContainer.GetPlayerData(request.playerName.GetAsString());
	bool online = player;

	ClientPackets::WhoResponse response;
	response.isOnline = online;
	response.zoneID = player.zoneID;
	response.playerName = request.playerName;
	SendRouted(request.requestor, sender.worldServerSysAddr, response);
}

void ChatPacketHandler::HandleShowAll(const ChatPackets::ShowAllRequest& request, const SystemAddress& sysAddr) {
	const auto& sender = Game::playerContainer.GetPlayerData(request.requestor);
	if (!sender) return;

	ClientPackets::ShowAllResponse response;
	response.playerCount = Game::playerContainer.GetPlayerCount();
	response.simCount = Game::playerContainer.GetSimCount();
	response.displayIndividualPlayers = request.displayIndividualPlayers;
	response.displayZoneData = request.displayZoneData;
	if (request.displayZoneData || request.displayIndividualPlayers) {
		for (auto& [playerID, playerData] : Game::playerContainer.GetAllPlayers()) {
			if (!playerData) continue;
			response.players.push_back({ playerData.playerName, playerData.zoneID });
		}
		// there is no terminator: the client reads playerCount entries, and prints garbage on a mismatch
		if (response.players.size() != response.playerCount) {
			LOG("Written players does not match actual players %zu != %i", response.players.size(), response.playerCount);
		}
	}
	SendRouted(request.requestor, sender.worldServerSysAddr, response);
}

// the structure the client uses to send this packet is shared in many chat messages
// that are sent to the server. Because of this, there are large gaps of unused data in chat messages
namespace {
	// Where a private message went, besides its channel
	struct ChatScope {
		LWOOBJID recipientId = LWOOBJID_EMPTY; // whispers
		std::string recipientName;
		int64_t guildId{};                     // guild chat
		LWOOBJID teamId{};                     // team chat
	};

	// The world's chat filter, as zone chat uses it. Whispers to a best friend use the relaxed list, as the world's string check does.
	bool PassesChatFilter(const PlayerData& sender, const std::string& message, const bool allowList = true) {
		return !Game::chatFilter || Game::chatFilter->IsSentenceOkay(message, sender.gmLevel, allowList).empty();
	}

	// What zone chat tells a muted player, sent for the chat this server delivers
	// "You are muted until ..." to a muted player who tried to chat
	ChatPackets::Client::SystemMessage MuteNotice(const PlayerData& sender) {
		char buffer[32] = "brought up for review.";
		if (sender.muteExpire != 1) {
			const time_t expire = sender.muteExpire;
			if (const std::tm* ptm = std::localtime(&expire)) std::strftime(buffer, sizeof(buffer), "%a, %d.%m.%Y %H:%M:%S", ptm);
		}
		return ChatPackets::Client::SystemMessage(u"You are muted until " + GeneralUtils::ASCIIToUTF16(buffer));
	}

	// Whispers, team and guild chat, for moderation (log_chat=0 turns chat logging off, log_private_chat=0 just these).
	// Written with what the chat filter thought of it: a message the filter stops is logged as blocked and goes to nobody.
	void LogChat(const PlayerData& sender, const std::string& channel, const std::string& message, const bool passed, const ChatScope& scope = {}) {
		if (Game::config->GetValue("log_chat") == "0" || Game::config->GetValue("log_private_chat") == "0") return;
		IChatLog::ChatMessage entry;
		entry.time = static_cast<int64_t>(std::time(nullptr));
		entry.channel = channel;
		entry.senderId = sender.playerID;
		entry.senderName = sender.playerName;
		entry.recipientId = scope.recipientId == LWOOBJID_EMPTY ? 0 : scope.recipientId;
		entry.recipientName = scope.recipientName;
		entry.guildId = scope.guildId;
		entry.teamId = scope.teamId == LWOOBJID_EMPTY ? 0 : scope.teamId;
		entry.zoneId = sender.zoneID.GetMapID();
		entry.instanceId = sender.zoneID.GetInstanceID();
		entry.cloneId = sender.zoneID.GetCloneID();
		entry.message = message;
		entry.filtered = !passed;
		entry.blocked = !passed;
		try {
			if (const auto info = Database::Get()->GetCharacterInfo(sender.playerID)) entry.accountId = info->accountId;
			Database::Get()->InsertChatMessage(entry);
		} catch (const std::exception& ex) {
			LOG("Couldn't log a chat message: %s", ex.what());
		}
	}
}

void ChatPacketHandler::HandleChatMessage(const ChatPackets::GeneralChatMessage& chatMessage, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = chatMessage.playerID;

	const auto& sender = Game::playerContainer.GetPlayerData(playerID);
	if (!sender) return;
	if (sender.GetIsMuted()) {
		ChatPacketHandler::SendTo(sender, MuteNotice(sender));
		return;
	}

	// Messages longer than MAX_MESSAGE_LENGTH were dropped when read
	const eChatChannel channel = chatMessage.chatChannel;
	const LUWString& message = chatMessage.message;

	LOG("Got a message from (%s) via [%s]: %s", sender.playerName.c_str(), StringifiedEnum::ToString(channel).data(), message.GetAsString().c_str());

	switch (channel) {
	case eChatChannel::TEAM: {
		auto* team = TeamContainer::GetTeam(playerID);
		if (team == nullptr) return;
		const bool passed = PassesChatFilter(sender, message.GetAsString());
		LogChat(sender, "team", message.GetAsString(), passed, { .teamId = team->teamID });
		if (!passed) return;

		for (const auto memberId : team->memberIDs) {
			const auto& otherMember = Game::playerContainer.GetPlayerData(memberId);
			if (!otherMember) return;
			SendTo(otherMember, ChatPackets::Client::PrivateChatMessage(sender.playerID, sender.playerName, sender.gmLevel, otherMember.playerName, otherMember.gmLevel, eChatChannel::TEAM, eChatMessageResponseCode::SENT, message));
		}
		break;
	}
	case eChatChannel::GUILD: {
		// Sent by the world for /g, which is what the client's guild chat tab sends
		const auto members = ChatGuilds::Get().OnlineGuildmates(playerID);
		if (members.empty()) return;
		const auto guildMember = Database::Get()->GetGuildMember(playerID);
		const bool passed = PassesChatFilter(sender, message.GetAsString());
		LogChat(sender, "guild", message.GetAsString(), passed, { .guildId = guildMember ? guildMember->guildId : 0 });
		if (!passed) return;
		for (const auto memberId : members) {
			const auto& member = Game::playerContainer.GetPlayerData(memberId);
			if (member) SendTo(member, ChatPackets::Client::PrivateChatMessage(sender.playerID, sender.playerName, sender.gmLevel, member.playerName, member.gmLevel, eChatChannel::GUILD, eChatMessageResponseCode::SENT, message));
		}
		break;
	}
	default:
		LOG("Unhandled Chat channel [%s]", StringifiedEnum::ToString(channel).data());
		break;
	}
}

// the structure the client uses to send this packet is shared in many chat messages
// that are sent to the server. Because of this, there are large gaps of unused data in chat messages
void ChatPacketHandler::HandlePrivateChatMessage(const ChatPackets::PrivateChatMessage& chatMessage, const SystemAddress& sysAddr) {
	const LWOOBJID playerID = chatMessage.playerID;

	const auto& sender = Game::playerContainer.GetPlayerData(playerID);
	if (!sender) return;
	if (sender.GetIsMuted()) {
		ChatPacketHandler::SendTo(sender, MuteNotice(sender));
		return;
	}

	const eChatChannel channel = chatMessage.chatChannel;
	if (channel != eChatChannel::PRIVATE_CHAT) LOG("WARNING: Received Private chat with the wrong channel!");

	// Messages longer than MAX_MESSAGE_LENGTH were dropped when read
	auto receiverName = chatMessage.receiverName.GetAsString();
	const LUWString& message = chatMessage.message;

	LOG("Got a message from (%s) via [%s]: %s to %s", sender.playerName.c_str(), StringifiedEnum::ToString(channel).data(), message.GetAsString().c_str(), receiverName.c_str());

	const auto& receiver = Game::playerContainer.GetPlayerData(receiverName);
	if (!receiver) {
		PlayerData otherPlayer;
		otherPlayer.playerName = receiverName;
		auto responseType = Database::Get()->GetCharacterInfo(receiverName)
			? eChatMessageResponseCode::NOTONLINE
			: eChatMessageResponseCode::GENERALERROR;

		SendTo(sender, ChatPackets::Client::PrivateChatMessage(sender.playerID, sender.playerName, sender.gmLevel, otherPlayer.playerName, otherPlayer.gmLevel, eChatChannel::GENERAL, responseType, message));
		return;
	}

	// Check to see if they are friends
	// only freinds can whispr each other
	for (const auto& fr : receiver.friends) {
		if (fr.friendID == sender.playerID) {
			const bool passed = PassesChatFilter(sender, message.GetAsString(), !fr.isBestFriend);
			LogChat(sender, "whisper", message.GetAsString(), passed, { .recipientId = receiver.playerID, .recipientName = receiver.playerName });
			if (!passed) return;
			//To the sender:
			SendTo(sender, ChatPackets::Client::PrivateChatMessage(sender.playerID, sender.playerName, sender.gmLevel, receiver.playerName, receiver.gmLevel, eChatChannel::PRIVATE_CHAT, eChatMessageResponseCode::SENT, message));
			//To the receiver:
			SendTo(receiver, ChatPackets::Client::PrivateChatMessage(sender.playerID, sender.playerName, sender.gmLevel, receiver.playerName, receiver.gmLevel, eChatChannel::PRIVATE_CHAT, eChatMessageResponseCode::RECEIVEDNEWWHISPER, message));
			return;
		}
	}
	SendTo(sender, ChatPackets::Client::PrivateChatMessage(sender.playerID, sender.playerName, sender.gmLevel, receiver.playerName, receiver.gmLevel, eChatChannel::GENERAL, eChatMessageResponseCode::NOTFRIENDS, message));
}

void ChatPacketHandler::OnAchievementNotify(ChatPackets::AchievementNotify& notify, const SystemAddress& sysAddr) {
	const auto& playerData = Game::playerContainer.GetPlayerData(notify.earnerName.GetAsString());
	if (!playerData) return;

	for (const auto& myFriend : playerData.friends) {
		auto& friendData = Game::playerContainer.GetPlayerData(myFriend.friendID);
		if (friendData) {
			notify.targetPlayerName.string = GeneralUtils::ASCIIToUTF16(friendData.playerName);
			LOG_DEBUG("Sending achievement notify to %s", notify.targetPlayerName.GetAsString().c_str());

			SendRouted(friendData.playerID, friendData.worldServerSysAddr, notify);
		}
	}
}

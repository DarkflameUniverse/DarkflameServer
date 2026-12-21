#ifndef __GAMEDEPENDENCIES__H__
#define __GAMEDEPENDENCIES__H__

#include "Game.h"
#include "Logger.h"
#include "dServer.h"
#include "CDClientManager.h"
#include "EntityInfo.h"
#include "EntityManager.h"
#include "dConfig.h"
#include "dZoneManager.h"
#include "GameDatabase/TestSQL/TestSQLDatabase.h"
#include "Database.h"
#include <gtest/gtest.h>
#include "ServiceType.h"
#include "MessageType/Client.h"
#include "MessageType/Game.h"
#include <memory>
#include <vector>

class dZoneManager;
class AssetManager;

class dServerMock : public dServer {
public:
	// A packet sent: a copy of its bits, where it went and whether it went to everyone
	struct SentPacket {
		std::shared_ptr<RakNet::BitStream> bitStream;
		SystemAddress sysAddr;
		bool broadcast{};
	};

	// A game message sent: its target and id, with the reader at its data
	struct SentGameMessage {
		LWOOBJID target{};
		MessageType::Game msgId{};
		std::shared_ptr<RakNet::BitStream> data;
		SystemAddress sysAddr;
		bool broadcast{};
	};

private:
	// A copy: the bitstreams sent are usually on the sender's stack
	std::unique_ptr<RakNet::BitStream> sentBitStream;
	std::vector<SentPacket> sentPackets;
public:
	dServerMock() {};
	~dServerMock() {};
	RakNet::BitStream* GetMostRecentBitStream() { return sentBitStream.get(); };
	void Send(RakNet::BitStream& bitStream, const SystemAddress& sysAddr, bool broadcast) override {
		sentBitStream = std::make_unique<RakNet::BitStream>(bitStream.GetData(), bitStream.GetNumberOfBytesUsed(), true);
		sentBitStream->SetWriteOffset(bitStream.GetNumberOfBitsUsed());
		auto copy = std::make_shared<RakNet::BitStream>(bitStream.GetData(), bitStream.GetNumberOfBytesUsed(), true);
		copy->SetWriteOffset(bitStream.GetNumberOfBitsUsed());
		sentPackets.push_back({ copy, sysAddr, broadcast });
	};
	const std::vector<SentPacket>& GetSentPackets() const { return sentPackets; }
	void ClearSentPackets() { sentPackets.clear(); }

	// The game messages among the packets sent, in order
	std::vector<SentGameMessage> GetSentGameMessages() const {
		std::vector<SentGameMessage> messages;
		for (const auto& packet : sentPackets) {
			auto stream = std::make_shared<RakNet::BitStream>(packet.bitStream->GetData(), packet.bitStream->GetNumberOfBytesUsed(), true);
			stream->SetWriteOffset(packet.bitStream->GetNumberOfBitsUsed());
			uint8_t packetID{};
			uint16_t serviceType{};
			uint32_t messageType{};
			uint8_t padding{};
			SentGameMessage message;
			uint16_t msgId{};
			if (!stream->Read(packetID) || !stream->Read(serviceType) || !stream->Read(messageType) || !stream->Read(padding)) continue;
			if (serviceType != static_cast<uint16_t>(ServiceType::CLIENT) || messageType != static_cast<uint32_t>(MessageType::Client::GAME_MSG)) continue;
			if (!stream->Read(message.target) || !stream->Read(msgId)) continue;
			message.msgId = static_cast<MessageType::Game>(msgId);
			message.data = stream;
			message.sysAddr = packet.sysAddr;
			message.broadcast = packet.broadcast;
			messages.push_back(message);
		}
		return messages;
	}

	// The game messages of this type sent, read back (with their target)
	template<typename Msg>
	std::vector<Msg> SentGameMessages() const {
		std::vector<Msg> found;
		const Msg prototype;
		for (const auto& message : GetSentGameMessages()) {
			if (message.msgId != prototype.msgId) continue;
			Msg msg;
			msg.target = message.target;
			if (msg.Deserialize(*message.data)) found.push_back(std::move(msg));
		}
		return found;
	}

	// How many game messages with this id were sent
	size_t CountSent(const MessageType::Game msgId) const {
		size_t count = 0;
		for (const auto& message : GetSentGameMessages()) count += message.msgId == msgId;
		return count;
	}
	void SetZoneId(unsigned int zoneId) { mZoneID = zoneId; }
};

class GameDependenciesTest : public ::testing::Test {
protected:
	void SetUpDependencies() {
		info.pos = NiPoint3Constant::ZERO;
		info.rot = QuatUtils::IDENTITY;
		info.scale = 1.0f;
		info.spawner = nullptr;
		info.lot = 999;
		Game::logger = new Logger("./testing.log", true, true);
		Game::server = new dServerMock();
		Game::config = new dConfig("worldconfig.ini");
		Game::entityManager = new EntityManager();
		Game::zoneManager = new dZoneManager();
		Game::zoneManager->LoadZone(LWOZONEID(1, 0, 0));
		Database::_setDatabase(new TestSQLDatabase()); // this new is managed by the Database

		// Create a CDClientManager instance and load from defaults
		CDClientManager::LoadValuesFromDefaults();
	}

	void TearDownDependencies() {
		if (Game::server) delete Game::server;
		if (Game::entityManager) delete Game::entityManager;
		if (Game::zoneManager) delete Game::zoneManager;
		if (Game::logger) {
			Game::logger->Flush();
			delete Game::logger;
		}
		if (Game::config) delete Game::config;
	}

	EntityInfo info{};
};

#endif //!__GAMEDEPENDENCIES__H__

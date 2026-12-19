#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <thread>
#include <vector>

#include "MessageIdentifiers.h"
#include "RakNetworkFactory.h"
#include "RakPeerInterface.h"
#include "SocketLayer.h"

#include "RakNetTestUtils.h"

using namespace RakNetTestUtils;
using namespace std::chrono_literals;

namespace {
	void CloseSocket(const SOCKET socket) {
#ifdef _WIN32
		closesocket(socket);
#else
		close(socket);
#endif
	}
}

/**
 * Runs a real RakPeer server on loopback and attacks it from a raw UDP socket, the same way someone on the internet would.
 * No password or handshake is needed: a 2 byte ID_OPEN_CONNECTION_REQUEST is enough for the server to start parsing
 * our datagrams. Each test then checks that a normal client can still connect and send a message.
 */
class RakNetPeerTests : public ::testing::Test {
protected:
	void SetUp() override {
		m_Server = RakNetworkFactory::GetRakPeerInterface();
		SocketDescriptor descriptor(0, nullptr);
		ASSERT_TRUE(m_Server->Startup(4, 0, &descriptor, 1));
		m_Server->SetMaximumIncomingConnections(4);
		m_Port = m_Server->GetInternalID().port;
		m_Attacker = SocketLayer::Instance()->CreateBoundSocket(0, false, nullptr);
	}

	void TearDown() override {
		CloseSocket(m_Attacker);
		// Shutdown joins the server's update thread, so a server stuck in a loop would hang the test here too
		auto* const server = m_Server;
		RunWithDeadline(10s, [server]() {
			server->Shutdown(100);
			RakNetworkFactory::DestroyRakPeerInterface(server);
		});
	}

	void SendRaw(const char* data, const int32_t length) {
		SocketLayer::Instance()->SendTo(m_Attacker, data, length, "127.0.0.1", m_Port);
	}

	void SendDatagram(const std::vector<AckRange>& acks, const std::vector<FakePacket>& packets) {
		RakNet::BitStream bitStream;
		WriteDatagram(bitStream, acks, packets);
		SendRaw(reinterpret_cast<const char*>(bitStream.GetData()), static_cast<int32_t>(bitStream.GetNumberOfBytesUsed()));
	}

	// Gets the server to create an unverified remote system for the attacker socket, so its datagrams reach the reliability layer
	void OpenConnection() {
		const char request[2] = { static_cast<char>(ID_OPEN_CONNECTION_REQUEST), 0 };
		SendRaw(request, sizeof(request));
		std::this_thread::sleep_for(100ms);
	}

	// Connect a normal client and send the server one message. False if the server stopped processing network traffic.
	bool ServerStillWorks() {
		auto* const client = RakNetworkFactory::GetRakPeerInterface();
		SocketDescriptor descriptor(0, nullptr);
		client->Startup(1, 0, &descriptor, 1);
		client->Connect("127.0.0.1", m_Port, nullptr, 0);

		bool connected = false;
		bool delivered = false;
		SystemAddress serverAddress = UNASSIGNED_SYSTEM_ADDRESS;
		const auto deadline = std::chrono::steady_clock::now() + 5s;

		while (!delivered && std::chrono::steady_clock::now() < deadline) {
			for (auto* packet = client->Receive(); packet; packet = client->Receive()) {
				if (packet->data[0] == ID_CONNECTION_REQUEST_ACCEPTED) {
					connected = true;
					serverAddress = packet->systemAddress;
					const char message[2] = { static_cast<char>(ID_USER_PACKET_ENUM), 42 };
					client->Send(message, sizeof(message), HIGH_PRIORITY, RELIABLE_ORDERED, 0, serverAddress, false);
				}
				client->DeallocatePacket(packet);
			}

			for (auto* packet = m_Server->Receive(); packet; packet = m_Server->Receive()) {
				if (connected && packet->length >= 2 && packet->data[0] == ID_USER_PACKET_ENUM && packet->data[1] == 42) delivered = true;
				m_Server->DeallocatePacket(packet);
			}

			std::this_thread::sleep_for(10ms);
		}

		client->Shutdown(100);
		RakNetworkFactory::DestroyRakPeerInterface(client);
		return delivered;
	}

	RakPeerInterface* m_Server{};
	uint16_t m_Port{};
	SOCKET m_Attacker{};
};

TEST_F(RakNetPeerTests, NormalClientCanConnect) {
	EXPECT_TRUE(ServerStillWorks());
}

// These IDs are only ever created locally. Receiving one from the network used to spin the server's receive loop forever.
TEST_F(RakNetPeerTests, ForgedInternalMessageIdsDoNotHangServer) {
	OpenConnection();

	FakePacket modified{};
	modified.messageNumber = 0;
	modified.data = { static_cast<uint8_t>(ID_MODIFIED_PACKET), 0 };
	FakePacket attemptFailed{};
	attemptFailed.messageNumber = 1;
	attemptFailed.data = { static_cast<uint8_t>(ID_CONNECTION_ATTEMPT_FAILED), 0 };
	SendDatagram({}, { modified, attemptFailed });
	std::this_thread::sleep_for(100ms);

	EXPECT_TRUE(ServerStillWorks());
}

// One forged ack range used to loop forever on the server's network thread
TEST_F(RakNetPeerTests, ForgedAckRangeDoesNotHangServer) {
	OpenConnection();
	SendDatagram({ { 0, 0xFFFFFFFF } }, {});
	std::this_thread::sleep_for(100ms);

	EXPECT_TRUE(ServerStillWorks());
}

// The attacker and the test client share 127.0.0.1, standing in for a forged source address.
// A datagram over 512 bytes from an unknown address used to ban its whole IP for 10 seconds, locking out everyone on it.
TEST_F(RakNetPeerTests, OversizedDatagramFromUnknownAddressDoesNotBanIp) {
	const std::vector<char> datagram(600, 0);
	SendRaw(datagram.data(), static_cast<int32_t>(datagram.size()));
	std::this_thread::sleep_for(100ms);

	EXPECT_TRUE(ServerStillWorks());
}

// An unverified sender whose first message isn't a connection request used to get its whole IP banned
TEST_F(RakNetPeerTests, NonsenseFromUnverifiedSenderDoesNotBanIp) {
	OpenConnection();

	FakePacket nonsense{};
	nonsense.messageNumber = 0;
	nonsense.reliability = RELIABLE;
	nonsense.data = { static_cast<uint8_t>(ID_USER_PACKET_ENUM), 0 };
	SendDatagram({}, { nonsense });
	std::this_thread::sleep_for(100ms);

	EXPECT_TRUE(ServerStillWorks());
}

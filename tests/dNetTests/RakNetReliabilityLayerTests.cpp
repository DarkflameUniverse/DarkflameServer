#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

#include "GetTime.h"
#include "MessageIdentifiers.h"
#include "RakMemoryOverride.h"
#include "RakNetStatistics.h"
#include "ReliabilityLayer.h"
#include "SocketLayer.h"

#include "RakNetTestUtils.h"

using namespace RakNetTestUtils;
using namespace std::chrono_literals;

namespace {
	constexpr int32_t g_mtuSize = 1228;

	void CloseSocket(const SOCKET socket) {
#ifdef _WIN32
		closesocket(socket);
#else
		close(socket);
#endif
	}
}

/**
 * Feeds hand built datagrams straight into a ReliabilityLayer, the same entry point RakPeer uses for every
 * datagram from a remote system, including ones that arrive before the connection is authenticated.
 */
class RakNetReliabilityLayerTests : public ::testing::Test {
protected:
	void SetUp() override {
		m_Layer = std::make_unique<ReliabilityLayer>();
		m_Address.SetBinaryAddress("127.0.0.1");
		m_Address.port = 9; // Discard port. Outgoing acks and sends go nowhere.
		m_Socket = SocketLayer::Instance()->CreateBoundSocket(0, false, "127.0.0.1");
	}

	void TearDown() override {
		m_Layer.reset();
		CloseSocket(m_Socket);
	}

	FakePacket Packet(const PacketReliability reliability, std::vector<uint8_t> data) {
		FakePacket packet{};
		packet.messageNumber = m_NextMessageNumber++;
		packet.reliability = reliability;
		packet.data = std::move(data);
		return packet;
	}

	FakePacket Ordered(const OrderingIndexType orderingIndex, const uint8_t payload, const uint8_t channel = 0) {
		auto packet = Packet(RELIABLE_ORDERED, { payload });
		packet.orderingChannel = channel;
		packet.orderingIndex = orderingIndex;
		return packet;
	}

	FakePacket Fragment(const PacketReliability reliability, const SplitPacketIndexType index, const SplitPacketIndexType count, std::vector<uint8_t> data) {
		auto packet = Packet(reliability, std::move(data));
		packet.isSplit = true;
		packet.splitPacketId = 7;
		packet.splitPacketIndex = index;
		packet.splitPacketCount = count;
		return packet;
	}

	void Feed(const std::vector<FakePacket>& packets, const std::vector<AckRange>& acks = {}) {
		RakNet::BitStream bitStream;
		WriteDatagram(bitStream, acks, packets);
		m_Layer->HandleSocketReceiveFromConnectedPlayer(reinterpret_cast<const char*>(bitStream.GetData()), bitStream.GetNumberOfBytesUsed(), m_Address, m_Plugins, g_mtuSize);
	}

	std::vector<std::vector<uint8_t>> ReceiveAll() {
		std::vector<std::vector<uint8_t>> messages;
		unsigned char* data = nullptr;
		for (auto bits = m_Layer->Receive(&data); bits > 0; bits = m_Layer->Receive(&data)) {
			messages.emplace_back(data, data + BITS_TO_BYTES(bits));
			rakFree(data);
		}
		return messages;
	}

	uint32_t ResendCount() {
		return m_Layer->GetStatistics()->messagesOnResendQueue;
	}

	void Update() {
		m_Layer->Update(m_Socket, m_Address, g_mtuSize, RakNet::GetTimeNS(), 0, m_Plugins);
	}

	// Queue reliable sends and update until they have all been sent and are waiting on the resend list for an ack
	void PutReliableMessagesInFlight(const uint32_t count) {
		const auto expected = ResendCount() + count;
		char message[32] = { static_cast<char>(ID_USER_PACKET_ENUM) };
		for (uint32_t i = 0; i < count; i++) {
			m_Layer->Send(message, sizeof(message) * 8, HIGH_PRIORITY, RELIABLE, 0, true, g_mtuSize, RakNet::GetTimeNS());
		}

		for (uint32_t i = 0; i < 400 && ResendCount() < expected; i++) {
			Update();
			std::this_thread::sleep_for(5ms);
		}
		ASSERT_EQ(ResendCount(), expected);
	}

	std::unique_ptr<ReliabilityLayer> m_Layer;
	SystemAddress m_Address;
	SOCKET m_Socket{};
	DataStructures::List<PluginInterface*> m_Plugins;
	MessageNumberType m_NextMessageNumber{};
};

// ---------------------------------------------------------------- Split packets

TEST_F(RakNetReliabilityLayerTests, ReassemblesAlignedFragments) {
	Feed({ Fragment(RELIABLE, 0, 3, { 'a', 'b', 'c' }) });
	Feed({ Fragment(RELIABLE, 2, 3, { 'g' }) });
	EXPECT_TRUE(ReceiveAll().empty());

	Feed({ Fragment(RELIABLE, 1, 3, { 'd', 'e', 'f' }) });
	const auto messages = ReceiveAll();
	ASSERT_EQ(messages.size(), 1u);
	EXPECT_EQ(messages[0], (std::vector<uint8_t>{ 'a', 'b', 'c', 'd', 'e', 'f', 'g' }));
}

// The reassembly buffer is sized from the summed bit length but each fragment is copied as whole bytes,
// so unaligned non-final fragments used to overflow the heap. One unaligned fragment rounds out evenly, so this
// uses three: the buffer would be BITS_TO_BYTES(9 * 3 + 8) = 5 bytes while the copy writes 2 + 2 + 2 + 1 = 7.
TEST_F(RakNetReliabilityLayerTests, DropsSetWithUnalignedFragment) {
	for (SplitPacketIndexType i = 0; i < 3; i++) {
		auto fragment = Fragment(RELIABLE, i, 4, { 'a', 'b' });
		fragment.bitLength = 9;
		Feed({ fragment });
	}
	Feed({ Fragment(RELIABLE, 3, 4, { 'c' }) });
	EXPECT_TRUE(ReceiveAll().empty());

	// The layer still works afterwards
	Feed({ Packet(RELIABLE, { 'o', 'k' }) });
	const auto messages = ReceiveAll();
	ASSERT_EQ(messages.size(), 1u);
	EXPECT_EQ(messages[0], (std::vector<uint8_t>{ 'o', 'k' }));
}

TEST_F(RakNetReliabilityLayerTests, RejectsFragmentIndexOutsideCount) {
	Feed({ Fragment(RELIABLE, 5, 2, { 'X' }) });
	Feed({ Fragment(RELIABLE, 0, 2, { 'a' }) });
	EXPECT_TRUE(ReceiveAll().empty());

	Feed({ Fragment(RELIABLE, 1, 2, { 'b' }) });
	const auto messages = ReceiveAll();
	ASSERT_EQ(messages.size(), 1u);
	EXPECT_EQ(messages[0], (std::vector<uint8_t>{ 'a', 'b' }));
}

// A duplicate index used to leak. The first copy must be the one that is kept.
TEST_F(RakNetReliabilityLayerTests, IgnoresDuplicateFragment) {
	Feed({ Fragment(RELIABLE, 0, 2, { 'a' }) });
	Feed({ Fragment(RELIABLE, 0, 2, { 'X' }) });
	Feed({ Fragment(RELIABLE, 1, 2, { 'b' }) });

	const auto messages = ReceiveAll();
	ASSERT_EQ(messages.size(), 1u);
	EXPECT_EQ(messages[0], (std::vector<uint8_t>{ 'a', 'b' }));
}

// The count of the first fragment decides when a set is complete, so a fragment claiming a different count
// used to be able to complete or corrupt the set
TEST_F(RakNetReliabilityLayerTests, RejectsFragmentWithDifferentCount) {
	Feed({ Fragment(RELIABLE, 0, 2, { 'a' }) });
	Feed({ Fragment(RELIABLE, 1, 3, { 'X' }) });
	EXPECT_TRUE(ReceiveAll().empty());

	Feed({ Fragment(RELIABLE, 1, 2, { 'b' }) });
	const auto messages = ReceiveAll();
	ASSERT_EQ(messages.size(), 1u);
	EXPECT_EQ(messages[0], (std::vector<uint8_t>{ 'a', 'b' }));
}

// An unordered fragment gets ordering channel 255. Completing its set from the sequenced path used to rebuild
// the packet with channel 255 and write waitingForSequencedPacketReadIndex[255], far past the 32 entry array.
TEST_F(RakNetReliabilityLayerTests, RejectsSetMixingSequencedAndUnorderedFragments) {
	Feed({ Fragment(UNRELIABLE, 0, 2, { 'a' }) });
	auto sequenced = Fragment(UNRELIABLE_SEQUENCED, 1, 2, { 'b' });
	sequenced.orderingChannel = 0;
	sequenced.orderingIndex = 0;
	Feed({ sequenced });

	EXPECT_TRUE(ReceiveAll().empty());
	EXPECT_FALSE(m_Layer->IsDeadConnection());
}

// Reliable sets used to be kept forever, letting a peer pin memory by never finishing one
TEST_F(RakNetReliabilityLayerTests, ExpiresStalledReliableSet) {
	m_Layer->SetTimeoutTime(1);
	Feed({ Fragment(RELIABLE, 0, 2, { 'a' }) });
	std::this_thread::sleep_for(20ms);
	Update();

	Feed({ Fragment(RELIABLE, 1, 2, { 'b' }) });
	EXPECT_TRUE(ReceiveAll().empty());
}

TEST_F(RakNetReliabilityLayerTests, DisconnectsWhenSplitBudgetExceeded) {
	const std::vector<uint8_t> chunk(1100, 0xAB);
	const SplitPacketIndexType maxFragments = 2 * MAX_BUFFERED_RECEIVE_BYTES / static_cast<SplitPacketIndexType>(chunk.size());

	for (SplitPacketIndexType i = 0; i < maxFragments && !m_Layer->IsDeadConnection(); i++) {
		Feed({ Fragment(UNRELIABLE, i, 0x00FFFFFF, chunk) });
	}

	EXPECT_TRUE(m_Layer->IsDeadConnection());
}

// ---------------------------------------------------------------- Ordered packets

TEST_F(RakNetReliabilityLayerTests, DeliversOutOfOrderPacketsInOrder) {
	Feed({ Ordered(2, 'c') });
	Feed({ Ordered(1, 'b') });
	EXPECT_TRUE(ReceiveAll().empty());

	Feed({ Ordered(0, 'a') });
	const auto messages = ReceiveAll();
	ASSERT_EQ(messages.size(), 3u);
	EXPECT_EQ(messages[0][0], 'a');
	EXPECT_EQ(messages[1][0], 'b');
	EXPECT_EQ(messages[2][0], 'c');
}

TEST_F(RakNetReliabilityLayerTests, OrderedChannelsAreIndependent) {
	Feed({ Ordered(1, 'x', 0) });
	Feed({ Ordered(0, 'y', 1) });

	const auto messages = ReceiveAll();
	ASSERT_EQ(messages.size(), 1u);
	EXPECT_EQ(messages[0][0], 'y');
}

// Two packets with the same ordering index used to both be buffered and both delivered
TEST_F(RakNetReliabilityLayerTests, DropsDuplicateOrderingIndex) {
	Feed({ Ordered(1, 'b') });
	Feed({ Ordered(1, 'X') });
	Feed({ Ordered(0, 'a') });

	const auto messages = ReceiveAll();
	ASSERT_EQ(messages.size(), 2u);
	EXPECT_EQ(messages[0][0], 'a');
	EXPECT_EQ(messages[1][0], 'b');
}

TEST_F(RakNetReliabilityLayerTests, DropsAlreadyDeliveredOrderingIndex) {
	Feed({ Ordered(0, 'a') });
	Feed({ Ordered(1, 'b') });
	ASSERT_EQ(ReceiveAll().size(), 2u);

	Feed({ Ordered(0, 'X') });
	EXPECT_TRUE(ReceiveAll().empty());
	EXPECT_FALSE(m_Layer->IsDeadConnection());
}

TEST_F(RakNetReliabilityLayerTests, BuffersUpToMaxOrderedDistance) {
	Feed({ Ordered(MAX_ORDERED_PACKET_DISTANCE - 1, 'z') });
	EXPECT_FALSE(m_Layer->IsDeadConnection());
}

// Out of order packets used to be buffered without limit
TEST_F(RakNetReliabilityLayerTests, DisconnectsWhenTooFarAhead) {
	Feed({ Ordered(MAX_ORDERED_PACKET_DISTANCE, 'z') });
	EXPECT_TRUE(m_Layer->IsDeadConnection());
}

// Swapped pairs keep one packet buffered at a time while the read index walks around the ring buffer several times
TEST_F(RakNetReliabilityLayerTests, DeliversInOrderAcrossRingBufferWrap) {
	const OrderingIndexType total = 3 * MAX_ORDERED_PACKET_DISTANCE;
	uint32_t delivered{};
	bool inOrder = true;

	for (OrderingIndexType i = 0; i < total; i += 2) {
		Feed({ Ordered(i + 1, static_cast<uint8_t>(i + 1)) });
		Feed({ Ordered(i, static_cast<uint8_t>(i)) });
		for (const auto& message : ReceiveAll()) {
			if (message[0] != static_cast<uint8_t>(delivered)) inOrder = false;
			delivered++;
		}
	}

	EXPECT_EQ(delivered, total);
	EXPECT_TRUE(inOrder);
	EXPECT_FALSE(m_Layer->IsDeadConnection());
}

// ---------------------------------------------------------------- Acks

TEST_F(RakNetReliabilityLayerTests, AckClearsOnlyThoseMessages) {
	PutReliableMessagesInFlight(50);
	Feed({}, { { 10, 19 } });
	EXPECT_EQ(ResendCount(), 40u);
}

TEST_F(RakNetReliabilityLayerTests, AckForUnsentMessagesIsIgnored) {
	PutReliableMessagesInFlight(50);
	Feed({}, { { 1000000, 2000000 } });
	EXPECT_EQ(ResendCount(), 50u);
}

TEST_F(RakNetReliabilityLayerTests, StaleAckBelowInFlightIsIgnored) {
	PutReliableMessagesInFlight(50);
	Feed({}, { { 0, 49 } });
	ASSERT_EQ(ResendCount(), 0u);

	PutReliableMessagesInFlight(10);
	Feed({}, { { 0, 49 } });
	EXPECT_EQ(ResendCount(), 10u);
}

// This range used to loop forever because the counter wrapped from 0xFFFFFFFF back to 0
TEST_F(RakNetReliabilityLayerTests, FullAckRangeDoesNotHang) {
	PutReliableMessagesInFlight(50);
	RunWithDeadline(5s, [this]() { Feed({}, { { 0, 0xFFFFFFFF } }); });
	EXPECT_EQ(ResendCount(), 0u);
}

TEST_F(RakNetReliabilityLayerTests, FullAckRangeWithNothingInFlightDoesNotHang) {
	RunWithDeadline(5s, [this]() { Feed({}, { { 0, 0xFFFFFFFF } }); });
	EXPECT_EQ(ResendCount(), 0u);
}

TEST_F(RakNetReliabilityLayerTests, AckRangeEndingAtMaxValueStopsAtNewestSent) {
	PutReliableMessagesInFlight(50);
	Feed({}, { { 0, 49 } });
	PutReliableMessagesInFlight(30);
	RunWithDeadline(5s, [this]() { Feed({}, { { 60, 0xFFFFFFFF } }); });
	EXPECT_EQ(ResendCount(), 10u);
}

TEST_F(RakNetReliabilityLayerTests, ManyWideAckRangesDoNotStall) {
	PutReliableMessagesInFlight(20);
	std::vector<AckRange> ranges;
	for (MessageNumberType i = 0; i < 100; i++) ranges.push_back({ i * 1000, 0xFFFFFFFF - i });
	RunWithDeadline(5s, [this, &ranges]() { Feed({}, ranges); });
	EXPECT_EQ(ResendCount(), 0u);
}

// ---------------------------------------------------------------- Message numbers

TEST_F(RakNetReliabilityLayerTests, AcceptsMessageAtMaxHoleCount) {
	auto packet = Packet(RELIABLE, { 'a' });
	packet.messageNumber = MAX_RECEIVE_HOLE_COUNT;
	Feed({ packet });

	EXPECT_EQ(ReceiveAll().size(), 1u);
	EXPECT_FALSE(m_Layer->IsDeadConnection());
}

// Each message number skipped holds a slot for 60 seconds. The old limit of 1000000 let a peer make us hold up to 16MB.
TEST_F(RakNetReliabilityLayerTests, DisconnectsWhenMessageNumberTooFarAhead) {
	auto packet = Packet(RELIABLE, { 'a' });
	packet.messageNumber = MAX_RECEIVE_HOLE_COUNT + 1;
	Feed({ packet });

	EXPECT_TRUE(ReceiveAll().empty());
	EXPECT_TRUE(m_Layer->IsDeadConnection());
}

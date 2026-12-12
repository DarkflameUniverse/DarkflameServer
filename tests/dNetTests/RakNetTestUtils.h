#pragma once

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "BitStream.h"
#include "InternalPacket.h"
#include "PacketPriority.h"

/**
 * Helpers for building raw RakNet datagrams by hand, so tests can send the malformed input a real client never would.
 * The layout mirrors ReliabilityLayer::WriteToBitStreamFromInternalPacket and the parse in HandleSocketReceiveFromConnectedPlayer.
 */
namespace RakNetTestUtils {
	/**
	 * One internal packet inside a datagram
	 */
	struct FakePacket {
		MessageNumberType messageNumber{};
		PacketReliability reliability{ UNRELIABLE };
		uint8_t orderingChannel{};
		OrderingIndexType orderingIndex{};
		bool isSplit{};
		SplitPacketIdType splitPacketId{};
		SplitPacketIndexType splitPacketIndex{};
		SplitPacketIndexType splitPacketCount{};
		std::vector<uint8_t> data;
		// Length in bits written to the header. 0 means data.size() * 8. Lets a test claim an unaligned length.
		uint16_t bitLength{};
	};

	/**
	 * An inclusive range of message numbers to acknowledge
	 */
	struct AckRange {
		MessageNumberType min{};
		MessageNumberType max{};
	};

	/**
	 * Write a complete datagram: the ack block, the remote time flag, then each packet
	 * @param bitStream Stream to write into
	 * @param acks Ranges to acknowledge. Empty writes no ack block.
	 * @param packets Internal packets to append after the acks
	 */
	inline void WriteDatagram(RakNet::BitStream& bitStream, const std::vector<AckRange>& acks, const std::vector<FakePacket>& packets) {
		bitStream.Write(!acks.empty());
		if (!acks.empty()) {
			bitStream.Write<RemoteSystemTimeType>(0);
			bitStream.WriteCompressed(static_cast<uint16_t>(acks.size()));
			for (const auto& range : acks) {
				bitStream.Write(range.min == range.max);
				bitStream.Write(range.min);
				if (range.min != range.max) bitStream.Write(range.max);
			}
		}

		bitStream.Write(false); // No remote system time

		for (const auto& packet : packets) {
			const uint8_t reliability = static_cast<uint8_t>(packet.reliability);
			bitStream.Write(packet.messageNumber);
			bitStream.WriteBits(&reliability, 3, true);
			if (packet.reliability == UNRELIABLE_SEQUENCED || packet.reliability == RELIABLE_SEQUENCED || packet.reliability == RELIABLE_ORDERED) {
				bitStream.WriteBits(&packet.orderingChannel, 5, true);
				bitStream.Write(packet.orderingIndex);
			}

			bitStream.Write(packet.isSplit);
			if (packet.isSplit) {
				bitStream.Write(packet.splitPacketId);
				bitStream.WriteCompressed(packet.splitPacketIndex);
				bitStream.WriteCompressed(packet.splitPacketCount);
			}

			const uint16_t bitLength = packet.bitLength != 0 ? packet.bitLength : static_cast<uint16_t>(packet.data.size() * 8);
			bitStream.WriteCompressed(bitLength);
			bitStream.WriteAlignedBytes(packet.data.data(), static_cast<uint32_t>(packet.data.size()));
		}
	}

	/**
	 * Run fn on a worker thread and abort the whole test process if it doesn't finish in time.
	 * The bugs under test are infinite loops, so a hang must fail the test instead of stalling ctest.
	 * Keep gtest assertions out of fn and check results on the calling thread.
	 * @param deadline How long fn may take
	 * @param fn The code that might hang
	 */
	template <typename Fn>
	void RunWithDeadline(const std::chrono::milliseconds deadline, Fn&& fn) {
		auto done = std::make_shared<std::promise<void>>();
		auto future = done->get_future();
		std::thread worker([done, fn = std::forward<Fn>(fn)]() mutable {
			fn();
			done->set_value();
		});

		if (future.wait_for(deadline) == std::future_status::timeout) {
			std::fprintf(stderr, "Timed out after %lld ms. The code under test is probably stuck in a loop.\n", static_cast<long long>(deadline.count()));
			std::fflush(stderr);
			std::abort();
		}

		worker.join();
	}
}

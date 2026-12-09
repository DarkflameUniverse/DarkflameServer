#ifndef __REPLICALIVEBITS__H__
#define __REPLICALIVEBITS__H__

// Helpers for byte tests against live replica packets: a component block as live wrote it (its bits as hex, left
// aligned, and how many there are), cut from a 2014 capture serialization, compared with what a component writes for
// the same state; and whole serialization packets compared byte for byte.
#include <cstdint>
#include <string>
#include <string_view>

#include "BitStream.h"
#include "Entity.h"
#include "MessageIdentifiers.h"
#include "eReplicaPacketType.h"

namespace ReplicaLiveBits {
	// The stream's bits as '0'/'1' characters, so a failure shows where they differ
	inline std::string Of(const RakNet::BitStream& stream) {
		std::string bits;
		for (uint32_t i = 0; i < stream.GetNumberOfBitsUsed(); ++i) bits += (stream.GetData()[i / 8] & (0x80 >> (i % 8))) ? '1' : '0';
		return bits;
	}

	// The first `count` bits of `hex` as '0'/'1' characters
	inline std::string FromHex(const std::string_view hex, const uint32_t count) {
		std::string bits;
		for (const char c : hex) {
			const int nibble = c <= '9' ? c - '0' : c - 'a' + 10;
			for (int b = 3; b >= 0; b--) bits += (nibble >> b) & 1 ? '1' : '0';
		}
		bits.resize(count, '0');
		return bits;
	}

	// What the component writes for an update (or a construction)
	template<typename T>
	std::string Serialized(T& component, const bool initial = false) {
		RakNet::BitStream stream;
		component.Serialize(stream, initial);
		return Of(stream);
	}

	// A whole ID_REPLICA_MANAGER_SERIALIZE packet for the entity, as hex
	inline std::string SerializationHex(Entity& entity, const uint16_t network) {
		RakNet::BitStream stream;
		stream.Write<uint8_t>(ID_REPLICA_MANAGER_SERIALIZE);
		stream.Write(network);
		entity.WriteBaseReplicaData(stream, eReplicaPacketType::SERIALIZATION);
		entity.WriteComponents(stream, eReplicaPacketType::SERIALIZATION);
		static constexpr char digits[] = "0123456789abcdef";
		std::string hex;
		for (uint32_t i = 0; i < stream.GetNumberOfBytesUsed(); i++) {
			hex += digits[stream.GetData()[i] >> 4];
			hex += digits[stream.GetData()[i] & 15];
		}
		return hex;
	}
}

#endif  //!__REPLICALIVEBITS__H__

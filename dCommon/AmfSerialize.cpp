#include "AmfSerialize.h"

#include "Game.h"
#include "Logger.h"

#include <string>
#include <unordered_map>

namespace {
	// The strings already written in this AMF value, by their index (AMF3 string reference table). A string seen again
	// is written as a reference to its index, as live did; the empty string is never a reference.
	using StringTable = std::unordered_map<std::string, uint32_t>;

	void WriteValue(RakNet::BitStream& bs, AMFBaseValue& value, StringTable& strings);
}

/**
 * A private function to write an value to a RakNet::BitStream
 * RakNet writes in the correct byte order - do not reverse this.
 */
void WriteUInt29(RakNet::BitStream& bs, uint32_t v) {
	unsigned char b4 = static_cast<unsigned char>(v);
	if (v < 0x00200000) {
		b4 = b4 & 0x7F;
		if (v > 0x7F) {
			unsigned char b3;
			v = v >> 7;
			b3 = static_cast<unsigned char>(v) | 0x80;
			if (v > 0x7F) {
				unsigned char b2;
				v = v >> 7;
				b2 = static_cast<unsigned char>(v) | 0x80;
				bs.Write(b2);
			}

			bs.Write(b3);
		}
	} else {
		unsigned char b1;
		unsigned char b2;
		unsigned char b3;

		v = v >> 8;
		b3 = static_cast<unsigned char>(v) | 0x80;
		v = v >> 7;
		b2 = static_cast<unsigned char>(v) | 0x80;
		v = v >> 7;
		b1 = static_cast<unsigned char>(v) | 0x80;

		bs.Write(b1);
		bs.Write(b2);
		bs.Write(b3);
	}

	bs.Write(b4);
}

/**
 * Writes a flag number to a RakNet::BitStream
 * RakNet writes in the correct byte order - do not reverse this.
 */
void WriteFlagNumber(RakNet::BitStream& bs, uint32_t v) {
	v = (v << 1) | 0x01;
	WriteUInt29(bs, v);
}

/**
 * Writes an AMFString to a RakNet::BitStream
 *
 * RakNet writes in the correct byte order - do not reverse this.
 */
void WriteAMFString(RakNet::BitStream& bs, const std::string& str, StringTable& strings) {
	if (!str.empty()) {
		const auto known = strings.find(str);
		if (known != strings.end()) {
			WriteUInt29(bs, known->second << 1);
			return;
		}
		strings.emplace(str, static_cast<uint32_t>(strings.size()));
	}
	WriteFlagNumber(bs, static_cast<uint32_t>(str.size()));
	bs.Write(str.c_str(), static_cast<uint32_t>(str.size()));
}

/**
 * Writes an U16 to a bitstream
 *
 * RakNet writes in the correct byte order - do not reverse this.
 */
void WriteAMFU16(RakNet::BitStream& bs, uint16_t value) {
	bs.Write(value);
}

/**
 * Writes an U32 to a bitstream
 *
 * RakNet writes in the correct byte order - do not reverse this.
 */
void WriteAMFU32(RakNet::BitStream& bs, uint32_t value) {
	bs.Write(value);
}

/**
 * Writes an U64 to a bitstream
 *
 * RakNet writes in the correct byte order - do not reverse this.
 */
void WriteAMFU64(RakNet::BitStream& bs, uint64_t value) {
	bs.Write(value);
}

namespace {
	void WriteArray(RakNet::BitStream& bs, AMFArrayValue& value, StringTable& strings) {
		const uint32_t denseSize = value.GetDense().size();
		WriteFlagNumber(bs, denseSize);
		for (auto& [key, element] : value.GetAssociative()) {
			WriteAMFString(bs, key, strings);
			WriteValue(bs, *element, strings);
		}
		// The end of the associative part (the empty string)
		bs.Write(eAmf::Null);
		for (auto& element : value.GetDense()) WriteValue(bs, *element, strings);
	}

	void WriteValue(RakNet::BitStream& bs, AMFBaseValue& value, StringTable& strings) {
		const eAmf type = value.GetValueType();
		bs.Write(type);
		switch (type) {
		case eAmf::Integer:
			WriteUInt29(bs, static_cast<AMFIntValue&>(value).GetValue());
			break;
		case eAmf::Double: {
			const double d = static_cast<AMFDoubleValue&>(value).GetValue();
			WriteAMFU64(bs, *reinterpret_cast<const uint64_t*>(&d));
			break;
		}
		case eAmf::String:
			WriteAMFString(bs, static_cast<AMFStringValue&>(value).GetValue(), strings);
			break;
		case eAmf::Array:
			WriteArray(bs, static_cast<AMFArrayValue&>(value), strings);
			break;
		default:
			LOG("Encountered unwritable AMFType %i!", type);
			[[fallthrough]];
		case eAmf::Undefined:
		case eAmf::Null:
		case eAmf::False:
		case eAmf::True:
		case eAmf::Date:
		case eAmf::Object:
		case eAmf::XML:
		case eAmf::XMLDoc:
		case eAmf::ByteArray:
		case eAmf::VectorInt:
		case eAmf::VectorUInt:
		case eAmf::VectorDouble:
		case eAmf::VectorObject:
		case eAmf::Dictionary:
			break;
		}
	}
}

// Each of these writes one whole AMF value, with its own string reference table

// Writes an AMFValue pointer to a RakNet::BitStream
template<>
void RakNet::BitStream::Write<AMFBaseValue&>(AMFBaseValue& value) {
	StringTable strings;
	WriteValue(*this, value, strings);
}

// Writes an AMFIntegerValue to BitStream
template<>
void RakNet::BitStream::Write<AMFIntValue&>(AMFIntValue& value) {
	WriteUInt29(*this, value.GetValue());
}

// Writes an AMFDoubleValue to BitStream
template<>
void RakNet::BitStream::Write<AMFDoubleValue&>(AMFDoubleValue& value) {
	double d = value.GetValue();
	WriteAMFU64(*this, *reinterpret_cast<uint64_t*>(&d));
}

// Writes an AMFStringValue to BitStream
template<>
void RakNet::BitStream::Write<AMFStringValue&>(AMFStringValue& value) {
	StringTable strings;
	WriteAMFString(*this, value.GetValue(), strings);
}

// Writes an AMFArrayValue to BitStream
template<>
void RakNet::BitStream::Write<AMFArrayValue&>(AMFArrayValue& value) {
	StringTable strings;
	WriteArray(*this, value, strings);
}

// Every wire message struct, one table (AllGameMessages.inc): a payload that is cut short is refused, whatever bytes a
// client sends are read without crashing, and what a struct reads it writes so that reading that again changes nothing.
#include "ActivityMessages.h"
#include "BuildingMessages.h"
#include "CombatMessages.h"
#include "EffectsMessages.h"
#include "GameDependencies.h"
#include "GameMessageTestUtils.h"
#include "InventoryMessages.h"
#include "MissionMessages.h"
#include "MovementMessages.h"
#include "ObjectMessages.h"
#include "PetMessages.h"
#include "PlayerMessages.h"
#include "PropertyMessages.h"
#include "QuickBuildMessages.h"
#include "RacingMessages.h"
#include "SkillMessages.h"
#include "TradeMessages.h"
#include "VendorMessages.h"
#include "ZoneMessages.h"

#include <gtest/gtest.h>

#include <fstream>
#include <sys/resource.h>
#include <unistd.h>
#include <functional>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace GameMessageTestUtils;

namespace {
	using Bytes = std::vector<uint8_t>;

	// A struct reads from a client only if it has a Deserialize of its own (the base one reads nothing and succeeds)
	template<typename T>
	constexpr bool kReads = !std::is_same_v<decltype(&T::Deserialize), bool (GameMessages::NetGameMsg::*)(RakNet::BitStream&)>;
	template<typename T>
	constexpr bool kWrites = !std::is_same_v<decltype(&T::Serialize), void (GameMessages::NetGameMsg::*)(RakNet::BitStream&) const>;

	void FromBytes(RakNet::BitStream& stream, const Bytes& bytes) {
		if (!bytes.empty()) stream.WriteBits(bytes.data(), static_cast<uint32_t>(bytes.size()) * 8, false);
	}

	void Prefix(RakNet::BitStream& prefix, const RakNet::BitStream& full, const uint32_t bits) {
		if (bits > 0) prefix.WriteBits(full.GetData(), bits, false);
	}

	// What a client could send: mostly zeros (empty strings, false flags) with a few bits set, from a seed
	Bytes Sparse(const uint32_t seed, const size_t size) {
		std::mt19937 random(seed);
		Bytes bytes(size, 0);
		for (uint32_t i = 0; i < 1 + seed % 8; i++) bytes[random() % size] |= static_cast<uint8_t>(1u << (random() % 8));
		return bytes;
	}

	template<typename T>
	void CheckMessage(const std::string& name) {
		SCOPED_TRACE(name);
		if constexpr (kReads<T>) {
			// Cut short: the default message written out, then cut at the start, in the middle and one bit before the end
			RakNet::BitStream full;
			if constexpr (kWrites<T>) {
				T().Serialize(full);
			}
			const auto bits = full.GetNumberOfBitsUsed();
			// These two read a payload they do not use: they accept a message without it on purpose (see their Deserialize)
			const bool acceptsMissingPayload = name == "SelectSkill" || name == "ConfirmDonationOnPlayer";
			if (bits > 0 && !acceptsMissingPayload) {
				for (const uint32_t cut : { 0u, bits / 2, bits - 1 }) {
					RakNet::BitStream prefix;
					Prefix(prefix, full, cut);
					T copy;
					EXPECT_FALSE(copy.Deserialize(prefix)) << "cut at " << cut << " of " << bits << " bits";
				}
			}

			// Whatever bytes arrive: no crash, no exception. Ones that read are written and read again without change.
			std::vector<Bytes> inputs = { {}, Bytes(1, 0), Bytes(4, 0xFF), Bytes(64, 0xFF), Bytes(256, 0xFF), Bytes(256, 0) };
			for (uint32_t seed = 0; seed < 24; seed++) inputs.push_back(Sparse(seed, 64 + seed * 4));
			for (const auto& input : inputs) {
				RakNet::BitStream stream;
				FromBytes(stream, input);
				T read;
				bool ok = false;
				ASSERT_NO_THROW(ok = read.Deserialize(stream)) << "an exception reading " << input.size() << " bytes";
				if constexpr (kWrites<T>) {
					if (!ok) continue;
					RakNet::BitStream once;
					ASSERT_NO_THROW(read.Serialize(once));
					T second;
					RakNet::BitStream reread;
					Prefix(reread, once, once.GetNumberOfBitsUsed());
					if (!second.Deserialize(reread)) {
						ADD_FAILURE() << "what it wrote does not read back (" << input.size() << " byte input)";
						continue;
					}
					RakNet::BitStream twice;
					second.Serialize(twice);
					EXPECT_PACKET_EQ(FromBitStream(once), FromBitStream(twice));
				}
			}
		}
	}

	// The names in GameMessageFields.inc
	std::set<std::string> DecoderMessageNames() {
		std::set<std::string> names;
		std::ifstream file(std::string(DLU_SOURCE_DIR) + "/dGame/dGameMessages/GameMessageFields.inc");
		std::string line;
		const std::string marker = "ReadWith<GameMessages::";
		while (std::getline(file, line)) {
			const auto at = line.find(marker);
			if (at == std::string::npos) continue;
			const auto start = at + marker.size();
			names.insert(line.substr(start, line.find('>', start) - start));
		}
		return names;
	}

	// A message that trusts a length a client sent would allocate gigabytes: while the checks run the address space is
	// capped just above what the process uses, so that shows as an exception (a failure) and not as an out of memory kill
	class AddressSpaceCap {
	public:
		AddressSpaceCap() {
			getrlimit(RLIMIT_AS, &m_Old);
			unsigned long pages = 0;
			std::ifstream statm("/proc/self/statm");
			statm >> pages;
			rlimit cap = m_Old;
			cap.rlim_cur = static_cast<rlim_t>(pages) * static_cast<rlim_t>(sysconf(_SC_PAGESIZE)) + (1ull << 30);
			if (cap.rlim_cur < m_Old.rlim_cur) setrlimit(RLIMIT_AS, &cap);
		}
		~AddressSpaceCap() { setrlimit(RLIMIT_AS, &m_Old); }
	private:
		rlimit m_Old{};
	};

	struct Case {
		std::string name;
		std::function<void()> check;
	};

	std::vector<Case> Cases() {
		return {
#define X(Name) { #Name, [] { CheckMessage<GameMessages::Name>(#Name); } },
#include "AllGameMessages.inc"
#undef X
		};
	}
}

class GameMessageShortPayloadTests : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

// A message added to the decoder's table is added here too
TEST_F(GameMessageShortPayloadTests, TheTableHasEveryMessage) {
	std::set<std::string> listed;
	for (const auto& entry : Cases()) listed.insert(entry.name);
	const auto decoder = DecoderMessageNames();
	ASSERT_GT(decoder.size(), 250u) << "GameMessageFields.inc was not found";
	for (const auto& name : decoder) EXPECT_TRUE(listed.contains(name)) << name << " is in the decoder but not in AllGameMessages.inc";
	for (const auto& name : listed) EXPECT_TRUE(decoder.contains(name)) << name << " is in AllGameMessages.inc but not in the decoder";
}

TEST_F(GameMessageShortPayloadTests, EveryMessageRefusesShortPayloadsAndSurvivesAnyBytes) {
	const AddressSpaceCap cap;
	for (const auto& entry : Cases()) entry.check();
}

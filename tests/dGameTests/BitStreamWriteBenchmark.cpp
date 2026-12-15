// What the by-value BitStream::Write of strings costs (issue 1197). Off by default:
//   ./dGameTests --gtest_also_run_disabled_tests --gtest_filter='*BitStreamWriteBenchmark*'
#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <functional>

#include "BitStream.h"
#include "BitStreamUtils.h"

namespace {
	double Time(const std::function<void(RakNet::BitStream&)>& write) {
		constexpr int count = 1000000;
		RakNet::BitStream stream;
		const auto start = std::chrono::steady_clock::now();
		for (int i = 0; i < count; i++) {
			stream.ResetWritePointer();
			write(stream);
		}
		const auto end = std::chrono::steady_clock::now();
		return std::chrono::duration<double, std::nano>(end - start).count() / count;
	}
}

TEST(BitStreamWriteBenchmark, DISABLED_StringWrites) {
	const std::string name = "A character name of 33 chars max";
	const std::u16string wideName = u"A character name of 33 chars max";
	const std::string longText(1024, 'x');
	std::printf("%-34s %8.1f ns\n", "WriteBits 32 bytes (no copy)", Time([&](RakNet::BitStream& s) { s.WriteBits(reinterpret_cast<const unsigned char*>(name.data()), name.size() * 8); }));
	std::printf("%-34s %8.1f ns\n", "Write<std::string> 32 bytes", Time([&](RakNet::BitStream& s) { s.Write(name); }));
	std::printf("%-34s %8.1f ns\n", "Write<std::string> 1024 bytes", Time([&](RakNet::BitStream& s) { s.Write(longText); }));
	std::printf("%-34s %8.1f ns\n", "Write<LUString> 33", Time([&](RakNet::BitStream& s) { s.Write(LUString(name)); }));
	std::printf("%-34s %8.1f ns\n", "Write<LUWString> 33", Time([&](RakNet::BitStream& s) { s.Write(LUWString(wideName)); }));
	std::printf("%-34s %8.1f ns\n", "Write<uint64_t>", Time([&](RakNet::BitStream& s) { s.Write<uint64_t>(0x1234); }));
}

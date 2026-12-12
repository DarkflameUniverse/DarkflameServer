#include <gtest/gtest.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>

#include "RakNetTypes.h"

namespace {
	SystemAddress MakeAddress(const char* ip, const uint16_t port) {
		SystemAddress address;
		address.SetBinaryAddress(ip);
		address.port = port;
		return address;
	}
}

TEST(RakNetSystemAddressTests, ToStringFormatsAddress) {
	const auto address = MakeAddress("192.168.1.20", 1001);
	EXPECT_STREQ(address.ToString(false), "192.168.1.20");
	EXPECT_STREQ(address.ToString(true), "192.168.1.20:1001");
}

// ToString used a shared static buffer index that the RakNet thread and the main thread raced on, which could
// push it past the end of the static array. With per-thread buffers each thread always reads back its own string.
// A race is timing dependent, so this can pass by luck on broken code, but it never fails on correct code.
TEST(RakNetSystemAddressTests, ToStringIsSafeAcrossThreads) {
	const auto first = MakeAddress("10.0.0.1", 1111);
	const auto second = MakeAddress("172.16.254.200", 65000);
	std::atomic<uint32_t> mismatches{};

	const auto hammer = [&mismatches](const SystemAddress& address, const std::string expected) {
		for (uint32_t i = 0; i < 200000; i++) {
			if (expected != address.ToString(true)) mismatches++;
		}
	};

	std::thread firstThread(hammer, first, std::string("10.0.0.1:1111"));
	std::thread secondThread(hammer, second, std::string("172.16.254.200:65000"));
	firstThread.join();
	secondThread.join();

	EXPECT_EQ(mismatches.load(), 0u);
}

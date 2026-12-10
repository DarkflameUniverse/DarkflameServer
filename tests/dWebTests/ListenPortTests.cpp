#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include "Web.h"

// The web server is a process-wide object that is started once, so each of these runs in a process of its own (ctest)

TEST(ListenPortTests, NotListeningReportsNoPort) {
	EXPECT_EQ(Game::web.GetListenPort(), 0u);
}

TEST(ListenPortTests, PortZeroReportsTheRealPort) {
	ASSERT_TRUE(Game::web.Startup("127.0.0.1", 0));
	EXPECT_NE(Game::web.GetListenPort(), 0u);
	Game::web.Shutdown();
	EXPECT_EQ(Game::web.GetListenPort(), 0u);
}

TEST(ListenPortTests, ConfiguredPortIsReportedAsConfigured) {
	// A port the system just handed out and gave back
	uint32_t port = 0;
	bool started = false;
	for (int attempt = 0; attempt < 10 && !started; ++attempt) {
		const int sock = socket(AF_INET, SOCK_STREAM, 0);
		ASSERT_GE(sock, 0);
		sockaddr_in address{};
		address.sin_family = AF_INET;
		address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		ASSERT_EQ(bind(sock, reinterpret_cast<sockaddr*>(&address), sizeof(address)), 0);
		socklen_t length = sizeof(address);
		ASSERT_EQ(getsockname(sock, reinterpret_cast<sockaddr*>(&address), &length), 0);
		port = ntohs(address.sin_port);
		close(sock);
		started = Game::web.Startup("127.0.0.1", port);
	}
	if (!started) GTEST_SKIP() << "No loopback port could be had";
	EXPECT_EQ(Game::web.GetListenPort(), port);
	Game::web.Shutdown();
}

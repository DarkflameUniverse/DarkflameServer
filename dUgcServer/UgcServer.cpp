#include <chrono>
#include <csignal>
#include <ctime>
#include <string>
#include <thread>

//DLU Includes:
#include "BitStreamUtils.h"
#include "dCommonVars.h"
#include "dConfig.h"
#include "Database.h"
#include "Diagnostics.h"
#include "dServer.h"
#include "Game.h"
#include "Logger.h"
#include "MessageType/Master.h"
#include "Server.h"
#include "ServiceType.h"
#include "UgcFileServer.h"
#include "Web.h"

/**
 * The UgcServer serves the UGC icons clients download over HTTP (UgcFileServer). It is its own process so that
 * nothing that goes wrong serving the internet, even a crash, can take the master down: the master starts it,
 * starts it again as soon as it stops or stops sending its heartbeat, and stops it when the server shuts down.
 */

namespace Game {
	Logger* logger = nullptr;
	dServer* server = nullptr;
	dConfig* config = nullptr;
	Game::signal_t lastSignal = 0;
	std::mt19937 randomEngine;
}

namespace {
	using Clock = std::chrono::steady_clock;

	// How long requests are waited for each frame, which paces the loop
	constexpr int32_t FRAME_MS = mediumFrameDelta;
	constexpr auto LOG_FLUSH_INTERVAL = std::chrono::seconds(30);
	constexpr auto SQL_PING_INTERVAL = std::chrono::minutes(10);
	// How long it runs without the master before it shuts down
	constexpr auto MASTER_TIMEOUT = std::chrono::seconds(1);
	// How often it tells the master it still runs. From the main loop, so it stops when the loop is stuck.
	constexpr auto HEARTBEAT_INTERVAL = std::chrono::seconds(1);
	// When started again after a crash, the port may not be free at once
	constexpr uint32_t STARTUP_ATTEMPTS = 10;
	constexpr auto STARTUP_RETRY_DELAY = std::chrono::seconds(1);
}

int main(int argc, char** argv) {
	const auto curTimeStr = std::to_string(time(nullptr));
	const auto serviceName = "UgcServer_" + curTimeStr;
	Diagnostics::SetProcessName(serviceName);
	Diagnostics::SetProcessFileName(argv[0]);
	Diagnostics::Initialize();

	std::signal(SIGINT, Game::OnSignal);
	std::signal(SIGTERM, Game::OnSignal);

	Game::config = new dConfig("ugcconfig.ini");

	Server::SetupLogger(serviceName, "UgcServer");
	if (!Game::logger) return EXIT_FAILURE;
	Game::config->LogSettings();

	LOG("Starting UGC server...");
	LOG("Version: %s", PROJECT_VERSION);
	LOG("Compiled on: %s", __TIMESTAMP__);

	try {
		Database::Connect();
	} catch (std::exception& ex) {
		LOG("Got an error while connecting to the database: %s", ex.what());
		Database::Destroy(serviceName);
		delete Game::logger;
		delete Game::config;
		return EXIT_FAILURE;
	}

	// Turned off, it still runs and connects to the master, serving nothing, so the master doesn't keep starting it again
	const bool isOn = UgcFileServer::IsOn();
	if (!isOn) LOG("ugc_http_port is 0, not serving UGC icons");

	// Before connecting to the master: one that can't start, such as a second one on the same port, exits without the master knowing of it
	bool isServing = !isOn;
	for (uint32_t attempt = 1; !isServing && attempt <= STARTUP_ATTEMPTS && !Game::ShouldShutdown(); attempt++) {
		isServing = UgcFileServer::Startup([](const LWOOBJID blueprintId) {
			// The master makes it again. Its answer isn't needed: the client's next download finds the icon.
			if (!Game::server || !Game::server->GetIsConnectedToMaster()) return;

			CBITSTREAM;
			BitStreamUtils::WriteHeader(bitStream, ServiceType::MASTER, MessageType::Master::UGC_ICON_REQUEST);
			bitStream.Write(blueprintId);
			Game::server->SendToMaster(bitStream);
			LOG("The icon of blueprint %llu was deleted, asked the master to make it again", blueprintId);
		});
		if (isServing) break;
		LOG("Failed to start the UGC web server, attempt %u of %u", attempt, STARTUP_ATTEMPTS);
		std::this_thread::sleep_for(STARTUP_RETRY_DELAY);
	}
	if (!isServing) {
		Database::Destroy(serviceName);
		delete Game::logger;
		delete Game::config;
		return EXIT_FAILURE;
	}

	std::string masterIP;
	uint32_t masterPort = 1500;
	std::string masterPassword;
	const auto masterInfo = Database::Get()->GetMasterInfo();
	if (masterInfo) {
		masterIP = masterInfo->ip;
		masterPort = masterInfo->port;
		masterPassword = masterInfo->password;
	}
	LOG("Master is at %s:%d", masterIP.c_str(), masterPort);

	Game::randomEngine = std::mt19937(time(0));

	// Only to reach the master. Its own port is any free one and only takes the master's password, so it serves no one.
	Game::server = new dServer("localhost", 0, 0, 1, true, false, Game::logger, masterIP, masterPort, ServiceType::UGC, Game::config, &Game::lastSignal, masterPassword);

	auto nextLogFlush = Clock::now() + LOG_FLUSH_INTERVAL;
	auto nextSqlPing = Clock::now() + SQL_PING_INTERVAL;
	auto masterLostSince = Clock::now();
	auto nextHeartbeat = Clock::now();
	Game::logger->Flush();
	while (!Game::ShouldShutdown()) {
		const auto now = Clock::now();
		if (Game::server->GetIsConnectedToMaster()) {
			masterLostSince = now;
		} else if (now - masterLostSince >= MASTER_TIMEOUT) {
			LOG("No connection to master!");
			break;
		}

		// The master sends it nothing it handles: the answers to its icon requests aren't needed
		if (auto* const packet = Game::server->ReceiveFromMaster()) Game::server->DeallocateMasterPacket(packet);
		// Nothing should reach its own port, but whatever does is dropped
		while (auto* const packet = Game::server->Receive()) Game::server->DeallocatePacket(packet);

		if (Game::web.IsEnabled()) {
			Game::web.ReceiveRequests(FRAME_MS);
		} else {
			std::this_thread::sleep_for(std::chrono::milliseconds(FRAME_MS));
		}

		// Whether it serves icons, so the worlds send no client to download one while it doesn't
		if (now >= nextHeartbeat && Game::server->GetIsConnectedToMaster()) {
			CBITSTREAM;
			BitStreamUtils::WriteHeader(bitStream, ServiceType::MASTER, MessageType::Master::UGC_SERVER_HEARTBEAT);
			bitStream.Write<uint8_t>(isOn && Game::web.IsEnabled());
			Game::server->SendToMaster(bitStream);
			nextHeartbeat = now + HEARTBEAT_INTERVAL;
		}

		if (now >= nextLogFlush) {
			Game::logger->Flush();
			nextLogFlush = now + LOG_FLUSH_INTERVAL;
		}

		// Keeps the database connection alive
		if (now >= nextSqlPing) {
			Database::Get()->GetMasterInfo();
			nextSqlPing = now + SQL_PING_INTERVAL;
		}
	}

	LOG("Exited Main Loop! (signal %d)", Game::lastSignal);
	Database::Destroy(serviceName);
	delete Game::server;
	Game::server = nullptr;
	delete Game::logger;
	Game::logger = nullptr;
	delete Game::config;
	Game::config = nullptr;

	return EXIT_SUCCESS;
}

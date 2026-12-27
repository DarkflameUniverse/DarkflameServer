#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <map>
#include <string>
#include <thread>
#include <fstream>

#include <bcrypt/BCrypt.hpp>

#include <csignal>

//DLU Includes:
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "Database.h"
#include "MigrationRunner.h"
#include "Diagnostics.h"
#include "dCommonVars.h"
#include "dConfig.h"
#include "Logger.h"
#include "dServer.h"
#include "AssetManager.h"
#include "BinaryPathFinder.h"
#include "ServiceType.h"
#include "MessageType/Master.h"

//RakNet includes:
#include "RakNetDefines.h"

//Packet includes:

#include "AuthPackets.h"
#include "Game.h"
#include "InstanceManager.h"
#include "MasterPackets.h"
#include "FdbToSqlite.h"
#include "BitStreamUtils.h"
#include "Start.h"
#include "Server.h"
#include "CDZoneTableTable.h"
#include "eGameMasterLevel.h"
#include "StringifiedEnum.h"
#include "UgcRenderer.h"

namespace Game {
	Logger* logger = nullptr;
	dServer* server = nullptr;
	InstanceManager* im = nullptr;
	dConfig* config = nullptr;
	AssetManager* assetManager = nullptr;
	Game::signal_t lastSignal = 0;
	bool universeShutdownRequested = false;
	std::mt19937 randomEngine;
} //namespace Game

namespace {
	std::string g_ServiceName;

	struct Session {
		std::u16string key;
		std::chrono::steady_clock::time_point expiration{};
	};

	// How long a session key can be used to enter worlds after logging in
	constexpr std::chrono::hours g_SessionLifetime{ 24 };
}

bool shutdownSequenceStarted = false;
int ShutdownSequence(int32_t signal = -1);
int32_t FinalizeShutdown(int32_t signal = -1);
void HandlePacket(Packet* packet);
void HandlePackets();
// Sessions by username. Expired ones are kept so the next login still kicks anyone using them.
std::map<std::string, Session> activeSessions;
SystemAddress authServerMasterPeerSysAddr;
SystemAddress chatServerMasterPeerSysAddr;
// Unassigned until it connects. A SystemAddress is zero, not unassigned, unless set.
SystemAddress ugcServerMasterPeerSysAddr = UNASSIGNED_SYSTEM_ADDRESS;

namespace {
	// The UGC server serves the internet, so the master keeps it running whatever happens to it. It is started again as soon as
	// it stops, when its connection is lost, when it stops responding, and when it never connects, such as when it fails to start.
	bool g_IsUgcServerSupervised{};
	std::chrono::steady_clock::time_point g_UgcServerLaunchedAt{};
	constexpr std::chrono::seconds UGC_SERVER_CONNECT_TIMEOUT{ 30 };
	constexpr std::chrono::seconds UGC_SERVER_MAX_RETRY_DELAY{ 5 * 60 };
	// Doubles each time it doesn't connect, so a server that can't start isn't started over and over
	std::chrono::seconds g_UgcServerRetryDelay = UGC_SERVER_CONNECT_TIMEOUT;

	// It sends a heartbeat every second. Without one for a few seconds the worlds stop sending clients to download icons,
	// since a client that can't reach it is logged out, and without one for longer it is stuck, so it is started again.
	constexpr std::chrono::seconds UGC_SERVER_HEARTBEAT_TIMEOUT{ 3 };
	constexpr std::chrono::seconds UGC_SERVER_HANG_TIMEOUT{ 10 };
	std::chrono::steady_clock::time_point g_UgcServerHeartbeatAt{};
	bool g_IsUgcServerServing{};
	// What the worlds were told last
	bool g_IsUgcServerUp{};

	void LaunchUgcServer() {
		g_IsUgcServerSupervised = true;
		g_UgcServerLaunchedAt = std::chrono::steady_clock::now();
		StartUgcServer();
	}

	void SendUgcServerStatus(const SystemAddress& sysAddr) {
		CBITSTREAM;
		BitStreamUtils::WriteHeader(bitStream, ServiceType::MASTER, MessageType::Master::UGC_SERVER_STATUS);
		bitStream.Write<uint8_t>(g_IsUgcServerUp);
		Game::server->Send(bitStream, sysAddr, false);
	}

	// Tells every world when the UGC server starts or stops serving icons
	void UpdateUgcServerStatus() {
		const bool isUp = ugcServerMasterPeerSysAddr != UNASSIGNED_SYSTEM_ADDRESS && g_IsUgcServerServing
			&& std::chrono::steady_clock::now() - g_UgcServerHeartbeatAt < UGC_SERVER_HEARTBEAT_TIMEOUT;
		if (isUp == g_IsUgcServerUp) return;

		g_IsUgcServerUp = isUp;
		LOG("The UGC server %s", isUp ? "serves icons" : "does not serve icons, the worlds hold their icon answers until it does");
		if (!Game::im) return;

		for (const auto& instance : Game::im->GetInstances()) {
			if (!instance) continue;

			// Not connected yet: told when it connects
			const auto& sysAddr = instance->GetSysAddr();
			if (sysAddr == SystemAddress{} || sysAddr == UNASSIGNED_SYSTEM_ADDRESS) continue;
			SendUgcServerStatus(sysAddr);
		}
	}

	// It stopped, such as when it crashed. Started again at once when it had connected, or else when it is due.
	void OnUgcServerStopped() {
		const bool wasConnected = ugcServerMasterPeerSysAddr != UNASSIGNED_SYSTEM_ADDRESS;
		// Its lost connection is noticed later, and is then not taken for the new one's
		ugcServerMasterPeerSysAddr = UNASSIGNED_SYSTEM_ADDRESS;
		UpdateUgcServerStatus();
		if (!wasConnected) {
			LOG("The UGC server stopped before it connected");
			return;
		}

		LOG("The UGC server stopped, starting it again");
		LaunchUgcServer();
	}

	// Starts the UGC server again when it stopped responding, or when the one launched last never connected
	void SuperviseUgcServer() {
		UpdateUgcServerStatus();

		const auto now = std::chrono::steady_clock::now();
		if (ugcServerMasterPeerSysAddr != UNASSIGNED_SYSTEM_ADDRESS) {
			if (now - g_UgcServerHeartbeatAt < UGC_SERVER_HANG_TIMEOUT) return;

			LOG("The UGC server did not respond for %lld seconds, starting it again", static_cast<int64_t>(UGC_SERVER_HANG_TIMEOUT.count()));
			ugcServerMasterPeerSysAddr = UNASSIGNED_SYSTEM_ADDRESS;
			UpdateUgcServerStatus();
			// Stops the stuck one first
			LaunchUgcServer();
			return;
		}

		if (!g_IsUgcServerSupervised || now - g_UgcServerLaunchedAt < g_UgcServerRetryDelay) return;

		LOG("The UGC server did not connect within %lld seconds, starting it again", static_cast<int64_t>(g_UgcServerRetryDelay.count()));
		g_UgcServerRetryDelay = std::min(g_UgcServerRetryDelay * 2, UGC_SERVER_MAX_RETRY_DELAY);
		LaunchUgcServer();
	}
}

int GenerateBCryptPassword(const std::string& password, const int workFactor, char salt[BCRYPT_HASHSIZE], char hash[BCRYPT_HASHSIZE]) {
	int32_t bcryptState = ::bcrypt_gensalt(workFactor, salt);
	assert(bcryptState == 0);
	bcryptState = ::bcrypt_hashpw(password.c_str(), salt, hash);
	assert(bcryptState == 0);
	return 0;
}

int main(int argc, char** argv) {
	constexpr uint32_t masterFramerate = mediumFramerate;
	constexpr uint32_t masterFrameDelta = mediumFrameDelta;
	const auto curTimeStr = std::to_string(time(nullptr));
	g_ServiceName = "MasterServer_" + curTimeStr;
	Diagnostics::SetProcessName(g_ServiceName);
	Diagnostics::SetProcessFileName(argv[0]);
	Diagnostics::Initialize();

#if defined(_WIN32) && defined(MARIADB_PLUGIN_DIR_OVERRIDE)
	_putenv_s("MARIADB_PLUGIN_DIR", MARIADB_PLUGIN_DIR_OVERRIDE);
#endif

	//Triggers the shutdown sequence at application exit
	std::atexit([]() { ShutdownSequence(); });
	std::signal(SIGINT, Game::OnSignal);
	std::signal(SIGTERM, Game::OnSignal);

	Game::config = new dConfig("masterconfig.ini");

	//Create all the objects we need to run our service:
	Server::SetupLogger(g_ServiceName, "MasterServer");
	if (!Game::logger) return EXIT_FAILURE;
	Game::config->LogSettings();

	auto folders = { "navmeshes", "migrations", "vanity" };

	for (const auto folder : folders) {
		if (!std::filesystem::exists(BinaryPathFinder::GetBinaryDir() / folder)) {
			std::string msg = "The (" +
				std::string(folder) +
				") folder was not copied to the binary directory. Please copy the (" +
				std::string(folder) +
				") folder from your download to the binary directory or re-run cmake.";
			LOG("%s", msg.c_str());
			// toss an error box up for windows users running the download
#ifdef DARKFLAME_PLATFORM_WIN32
			MessageBoxA(nullptr, msg.c_str(), "Missing Folder", MB_OK | MB_ICONERROR);
#endif
			return EXIT_FAILURE;
		}
	}

	if (!dConfig::Exists("authconfig.ini")) LOG("Could not find authconfig.ini, using default settings");
	if (!dConfig::Exists("chatconfig.ini")) LOG("Could not find chatconfig.ini, using default settings");
	if (!dConfig::Exists("masterconfig.ini")) LOG("Could not find masterconfig.ini, using default settings");
	if (!dConfig::Exists("sharedconfig.ini")) LOG("Could not find sharedconfig.ini, using default settings");
	if (!dConfig::Exists("ugcconfig.ini")) LOG("Could not find ugcconfig.ini, using default settings");
	if (!dConfig::Exists("worldconfig.ini")) LOG("Could not find worldconfig.ini, using default settings");


	const auto clientNetVersionString = Game::config->GetValue("client_net_version");
	const uint32_t clientNetVersion = GeneralUtils::TryParse<uint32_t>(clientNetVersionString).value_or(171022);

	LOG("Using net version %i", clientNetVersion);

	LOG("Starting Master server...");
	LOG("Version: %s", PROJECT_VERSION);
	LOG("Compiled on: %s", __TIMESTAMP__);

	//Connect to the MySQL Database
	try {
		Database::Connect();
	} catch (std::exception& ex) {
		LOG("Got an error while connecting to the database: %s", ex.what());
		LOG("Migrations not run");
		return EXIT_FAILURE;
	}

	try {
		std::string clientPathStr = Game::config->GetValue("client_location");
		if (clientPathStr.empty()) clientPathStr = "./res";
		std::filesystem::path clientPath = std::filesystem::path(clientPathStr);
		if (clientPath.is_relative()) {
			clientPath = BinaryPathFinder::GetBinaryDir() / clientPath;
		}

		Game::assetManager = new AssetManager(clientPath);
	} catch (std::runtime_error& ex) {
		LOG("Got an error while setting up assets: %s", ex.what());
		LOG("Is the provided client_location in Windows Onedrive? If so, remove it from Onedrive.");
		return EXIT_FAILURE;
	}

	MigrationRunner::RunMigrations();
	Database::Get()->Commit();
	const auto resServerPath = BinaryPathFinder::GetBinaryDir() / "resServer";
	std::filesystem::create_directories(resServerPath);
	const bool cdServerExists = std::filesystem::exists(resServerPath / "CDServer.sqlite");
	const bool oldCDServerExists = std::filesystem::exists(Game::assetManager->GetResPath() / "CDServer.sqlite");
	const bool fdbExists = std::filesystem::exists(Game::assetManager->GetResPath() / "cdclient.fdb");
	const bool resServerPathExists = std::filesystem::is_directory(resServerPath);

	if (!resServerPathExists) {
		LOG("%s does not exist, creating it.", (resServerPath).c_str());
		if (!std::filesystem::create_directories(resServerPath)) {
			LOG("Failed to create %s", (resServerPath).string().c_str());
			return EXIT_FAILURE;
		}
	}

	if (!cdServerExists) {
		if (oldCDServerExists) {
			// If the file doesn't exist in the new CDServer location, copy it there.  We copy because we may not have write permissions from the previous directory.
			LOG("CDServer.sqlite is not located at resServer, but is located at res path.  Copying file...");
			std::filesystem::copy_file(Game::assetManager->GetResPath() / "CDServer.sqlite", resServerPath / "CDServer.sqlite");
		} else {
			LOG("%s could not be found in resServer or res. Looking for %s to convert to sqlite.",
				(resServerPath / "CDServer.sqlite").string().c_str(),
				(Game::assetManager->GetResPath() / "cdclient.fdb").string().c_str());

			auto cdclientStream = Game::assetManager->GetFile("cdclient.fdb");
			if (!cdclientStream) {
				LOG("Failed to load %s", (Game::assetManager->GetResPath() / "cdclient.fdb").string().c_str());
				throw std::runtime_error("Aborting initialization due to missing cdclient.fdb.");
			}

			LOG("Found %s.  Converting to SQLite", (Game::assetManager->GetResPath() / "cdclient.fdb").string().c_str());
			Game::logger->Flush();

			if (FdbToSqlite::Convert(resServerPath.string()).ConvertDatabase(cdclientStream) == false) {
				LOG("Failed to convert fdb to sqlite.");
				return EXIT_FAILURE;
			}
		}
	}

	//Connect to CDClient
	try {
		CDClientDatabase::Connect((BinaryPathFinder::GetBinaryDir() / "resServer" / "CDServer.sqlite").string());
	} catch (CppSQLite3Exception& e) {
		LOG("Unable to connect to CDServer SQLite Database");
		LOG("Error: %s", e.errorMessage());
		LOG("Error Code: %i", e.errorCode());
		return EXIT_FAILURE;
	}

	// Run migrations should any need to be run.
	MigrationRunner::RunSQLiteMigrations();

	// Check for the --migrations-only flag
	if ((argc > 1 &&
		(strcmp(argv[1], "--migrations-only") == 0 || strcmp(argv[1], "-m") == 0))) {
		LOG("Migrations only flag detected.  Exiting.");
		return EXIT_SUCCESS;
	}

	//If the first command line argument is -a or --account then make the user
	//input a username and password, with the password being hidden.
	bool createAccount = Database::Get()->GetAccountCount() == 0 && Game::config->GetValue("skip_account_creation") != "1";
	if (createAccount) {
		LOG("No accounts exist in the database.  Please create an account.");
	}
	if ((argc > 1 &&
		(strcmp(argv[1], "-a") == 0 || strcmp(argv[1], "--account") == 0)) || createAccount) {
		std::string username;
		std::string password;

		std::cout << "Enter a username: ";
		std::cin >> username;

		const auto checkIsAdmin = []() {
			std::string admin;
			std::cout << "What level of privilege should this account have? Please enter a number between 0 (Player) and 9 (Admin) inclusive. No entry will default to 0." << std::endl;
			std::cin >> admin;
			return admin;
			};

		auto accountId = Database::Get()->GetAccountInfo(username);
		if (accountId && accountId->id != 0) {
			LOG("Account with name \"%s\" already exists", username.c_str());
			std::cout << "Do you want to change the password of that account? [y/n]?";
			std::string prompt = "";
			std::cin >> prompt;
			if (prompt == "y" || prompt == "yes") {
				//Read the password from the console without echoing it.
#ifdef __linux__
		//This function is obsolete, but it only meant to be used by the
		//sysadmin to create their first account.
				password = getpass("Enter a password: ");
#else
				std::cout << "Enter a password: ";
				std::cin >> password;
#endif

				// Regenerate hash based on new password
				char salt[BCRYPT_HASHSIZE];
				char hash[BCRYPT_HASHSIZE];
				int res = GenerateBCryptPassword(password, 12, salt, hash);
				assert(res == 0);

				Database::Get()->UpdateAccountPassword(accountId->id, std::string(hash, BCRYPT_HASHSIZE));

				LOG("Account \"%s\" password updated successfully!", username.c_str());
			} else {
				LOG("Account \"%s\" was not updated.", username.c_str());
			}

			std::cout << "Update admin privileges? [y/n]? ";
			std::string admin;
			std::cin >> admin;
			bool updateAdmin = admin == "y" || admin == "yes";
			if (updateAdmin) {
				auto gmLevel = GeneralUtils::TryParse<int32_t>(checkIsAdmin()).value_or(0);
				if (gmLevel > 9 || gmLevel < 0) {
					LOG("Invalid admin level.  Defaulting to 0");
					gmLevel = 0;
				}
				Database::Get()->UpdateAccountGmLevel(accountId->id, static_cast<eGameMasterLevel>(gmLevel));
			}

			return EXIT_SUCCESS;
		}

		//Read the password from the console without echoing it.
#ifdef __linux__
		//This function is obsolete, but it only meant to be used by the
		//sysadmin to create their first account.
		password = getpass("Enter a password: ");
#else
		std::cout << "Enter a password: ";
		std::cin >> password;
#endif

		//Generate new hash for bcrypt
		char salt[BCRYPT_HASHSIZE];
		char hash[BCRYPT_HASHSIZE];
		int res = GenerateBCryptPassword(password, 12, salt, hash);
		assert(res == 0);

		//Create account
		try {
			Database::Get()->InsertNewAccount(username, std::string(hash, BCRYPT_HASHSIZE));
		} catch (std::exception& e) {
			LOG("A SQL error occurred!:\n %s", e.what());
			return EXIT_FAILURE;
		}

		LOG("Account created successfully!");

		accountId = Database::Get()->GetAccountInfo(username);
		if (accountId) {
			auto gmLevel = GeneralUtils::TryParse<int32_t>(checkIsAdmin()).value_or(0);
			if (gmLevel > 9 || gmLevel < 0) {
				LOG("Invalid admin level.  Defaulting to 0");
				gmLevel = 0;
			}
			Database::Get()->UpdateAccountGmLevel(accountId->id, static_cast<eGameMasterLevel>(gmLevel));
		}

		return EXIT_SUCCESS;
	}

	Game::randomEngine = std::mt19937(time(0));
	uint32_t maxClients = Game::config->GetValue("max_clients", 999);
	uint32_t ourPort = Game::config->GetValue("master_server_port", 2000);
	std::string ourIP = Game::config->GetValue("external_ip", "localhost");

	char salt[BCRYPT_HASHSIZE];
	char hash[BCRYPT_HASHSIZE];
	const auto& cfgPassword = Game::config->GetValue<std::string>("master_password", "3.25DARKFLAME1");
	int res = GenerateBCryptPassword(cfgPassword, 13, salt, hash);
	assert(res == 0);

	Game::server = new dServer(ourIP, ourPort, 0, maxClients, true, false, Game::logger, "", 0, ServiceType::MASTER, Game::config, &Game::lastSignal, hash);

	std::string master_server_ip = "localhost";
	const auto masterServerIPString = Game::config->GetValue("master_ip");
	if (!masterServerIPString.empty()) master_server_ip = masterServerIPString;

	if (master_server_ip == "") master_server_ip = Game::server->GetIP();
	IServers::MasterInfo info;
	info.ip = master_server_ip;
	info.port = Game::server->GetPort();
	info.password = hash;

	Database::Get()->SetMasterInfo(info);

	//Create additional objects here:
	Game::im = new InstanceManager(Game::server->GetIP());

	//Get CDClient initial information
	try {
		CDClientManager::LoadValuesFromDatabase();
	} catch (CppSQLite3Exception& e) {
		LOG("Failed to initialize CDServer SQLite Database");
		LOG("May be caused by corrupted file: %s", (Game::assetManager->GetResPath() / "CDServer.sqlite").string().c_str());
		LOG("Error: %s", e.errorMessage());
		LOG("Error Code: %i", e.errorCode());
		return EXIT_FAILURE;
	}

	// After every early return above, so the renderer's thread is always stopped by FinalizeShutdown
	UgcRenderer::Startup();

	//Depending on the config, start up servers:
	if (Game::config->GetValue("prestart_servers") != "0") {
		StartChatServer();
		// Serves UGC icons to the internet in its own process, so nothing that goes wrong there can take the master down
		LaunchUgcServer();

		Game::im->GetInstance(0, false, 0);
		Game::im->GetInstance(1000, false, 0);
		StartAuthServer();
	}

	auto t = std::chrono::high_resolution_clock::now();
	constexpr uint32_t logFlushTime = 15 * masterFramerate;
	constexpr uint32_t sqlPingTime = 10 * 60 * masterFramerate;
	constexpr uint32_t shutdownUniverseTime = 10 * 60 * masterFramerate;
	constexpr uint32_t instanceReadyTimeout = 30 * masterFramerate;
	uint32_t framesSinceLastFlush = 0;
	uint32_t framesSinceLastSQLPing = 0;
	uint32_t framesSinceKillUniverseCommand = 0;

	Game::logger->Flush();
	while (!Game::ShouldShutdown()) {
		//In world we'd update our other systems here.

		//Check for packets here:
		HandlePackets();

		UgcRenderer::Update();
		SuperviseUgcServer();

		//Push our log every 15s:
		if (framesSinceLastFlush >= logFlushTime) {
			Game::logger->Flush();
			framesSinceLastFlush = 0;
		} else
			framesSinceLastFlush++;

		//Every 10 min we ping our sql server to keep it alive hopefully:
		if (framesSinceLastSQLPing >= sqlPingTime) {
			//Find out the master's IP for absolutely no reason:
			std::string masterIP;
			uint32_t masterPort;
			auto masterInfo = Database::Get()->GetMasterInfo();
			if (masterInfo) {
				masterIP = masterInfo->ip;
				masterPort = masterInfo->port;
			}

			framesSinceLastSQLPing = 0;
		} else
			framesSinceLastSQLPing++;

		//10m shutdown for universe kill command
		if (Game::universeShutdownRequested) {
			if (framesSinceKillUniverseCommand >= shutdownUniverseTime) {
				//Break main loop and exit
				Game::lastSignal = -1;
			} else
				framesSinceKillUniverseCommand++;
		}

		const auto& instances = Game::im->GetInstances();

		for (const auto& instance : instances) {
			if (instance == nullptr) {
				break;
			}

			auto affirmTimeout = instance->GetAffirmationTimeout();

			if (!instance->GetPendingAffirmations().empty()) {
				affirmTimeout++;
			} else {
				affirmTimeout = 0;
			}

			instance->SetAffirmationTimeout(affirmTimeout);

			if (affirmTimeout == instanceReadyTimeout) {
				instance->Shutdown();
				instance->SetIsShuttingDown(true);

				Game::im->RedirectPendingRequests(instance);
			}
		}

		//Remove dead instances
		for (const auto& instance : instances) {
			if (instance == nullptr) {
				break;
			}

			if (instance->GetShutdownComplete()) {
				Game::im->RemoveInstance(instance);
			}
		}

		// Also kills off dead zombie instances
		if (ReapStoppedServers()) OnUgcServerStopped();

		t += std::chrono::milliseconds(masterFrameDelta);
		std::this_thread::sleep_until(t);
	}
	return ShutdownSequence(EXIT_SUCCESS);
}

// Handles the packets waiting for this frame, up to the same limits as WorldServer
void HandlePackets() {
	constexpr float maxPacketProcessingTime = 1.5f;
	constexpr uint32_t maxPacketsToProcess = 1024;
	float timeSpent = 0.0f;

	for (uint32_t curPacket = 0; curPacket < maxPacketsToProcess && timeSpent < maxPacketProcessingTime; curPacket++) {
		auto* const packet = Game::server->Receive();
		if (!packet) break;

		const auto t1 = std::chrono::high_resolution_clock::now();
		HandlePacket(packet);
		const auto t2 = std::chrono::high_resolution_clock::now();

		timeSpent += std::chrono::duration<float>(t2 - t1).count();
		Game::server->DeallocatePacket(packet);
	}
}

void HandlePacket(Packet* packet) {
	if (packet->length < 1) return;
	if (packet->data[0] == ID_DISCONNECTION_NOTIFICATION) {
		LOG("A server has disconnected");

		//Since this disconnection is intentional, we'll just delete it as
		//we'll start a new one anyway if needed:
		const auto& instance =
			Game::im->GetInstanceBySysAddr(packet->systemAddress);
		if (instance) {
			LOG("Actually disconnected from zone %i clone %i instance %i port %i", instance->GetMapID(), instance->GetCloneID(), instance->GetInstanceID(), instance->GetPort());
			Game::im->RemoveInstance(instance); //Delete the old
		}

		if (packet->systemAddress == chatServerMasterPeerSysAddr) {
			chatServerMasterPeerSysAddr = UNASSIGNED_SYSTEM_ADDRESS;
			StartChatServer();
		}

		if (packet->systemAddress == authServerMasterPeerSysAddr) {
			authServerMasterPeerSysAddr = UNASSIGNED_SYSTEM_ADDRESS;
			StartAuthServer();
		}

		if (packet->systemAddress == ugcServerMasterPeerSysAddr) {
			ugcServerMasterPeerSysAddr = UNASSIGNED_SYSTEM_ADDRESS;
			LaunchUgcServer();
		}
	}

	if (packet->data[0] == ID_CONNECTION_LOST) {
		LOG("A server has lost the connection");

		const auto& instance =
			Game::im->GetInstanceBySysAddr(packet->systemAddress);
		if (instance) {
			LWOZONEID zoneID = instance->GetZoneID(); //Get the zoneID so we can recreate a server
			Game::im->RemoveInstance(instance); //Delete the old
		}

		if (packet->systemAddress == chatServerMasterPeerSysAddr) {
			chatServerMasterPeerSysAddr = UNASSIGNED_SYSTEM_ADDRESS;
			StartChatServer();
		}

		if (packet->systemAddress == authServerMasterPeerSysAddr) {
			authServerMasterPeerSysAddr = UNASSIGNED_SYSTEM_ADDRESS;
			StartAuthServer();
		}

		// Such as when it crashed
		if (packet->systemAddress == ugcServerMasterPeerSysAddr) {
			ugcServerMasterPeerSysAddr = UNASSIGNED_SYSTEM_ADDRESS;
			LaunchUgcServer();
		}
	}

	if (packet->length < 4) return;

	if (static_cast<ServiceType>(packet->data[1]) == ServiceType::MASTER) {
		switch (static_cast<MessageType::Master>(packet->data[3])) {

		case MessageType::Master::REQUEST_ZONE_TRANSFER: {
			LOG("Received zone transfer req");
			CINSTREAM_SKIP_HEADER;
			uint64_t requestID = 0;
			uint8_t mythranShift = false;
			uint32_t zoneID = 0;
			uint32_t zoneClone = 0;

			inStream.Read(requestID);
			inStream.Read(mythranShift);
			inStream.Read(zoneID);
			inStream.Read(zoneClone);
			if (shutdownSequenceStarted) {
				LOG("Shutdown sequence has been started.  Not creating a new zone.");
				break;
			}
			const auto& in = Game::im->GetInstance(zoneID, false, zoneClone);

			for (const auto& instance : Game::im->GetInstances()) {
				LOG("Instance: %i/%i/%i -> %i %s", instance->GetMapID(), instance->GetCloneID(), instance->GetInstanceID(), instance == in, instance->GetSysAddr().ToString());
			}

			if (in && !in->GetIsReady()) //Instance not ready, make a pending request
			{
				in->GetPendingRequests().push_back({ requestID, static_cast<bool>(mythranShift), packet->systemAddress });
				LOG("Server not ready, adding pending request %llu %i %i", requestID, zoneID, zoneClone);
				break;
			}

			//Instance is ready, transfer
			LOG("Responding to transfer request %llu for zone %i %i", requestID, zoneID, zoneClone);
			Game::im->RequestAffirmation(in, { requestID, static_cast<bool>(mythranShift), packet->systemAddress });
			break;
		}

		case MessageType::Master::SERVER_INFO: {
			//MasterPackets::HandleServerInfo(packet);

			//This is here because otherwise we'd have to include IM in
			//non-master servers. This packet allows us to add World
			//servers back if master crashed
			CINSTREAM_SKIP_HEADER;

			uint32_t theirPort = 0;
			uint32_t theirZoneID = 0;
			uint32_t theirInstanceID = 0;
			ServiceType theirServerType;
			LUString theirIP;

			inStream.Read(theirPort);
			inStream.Read(theirZoneID);
			inStream.Read(theirInstanceID);
			inStream.Read(theirServerType);
			inStream.Read(theirIP);

			switch (theirServerType) {
			case ServiceType::WORLD:
				if (!Game::im->IsPortInUse(theirPort)) {
					auto in = std::make_unique<Instance>(theirIP.string, theirPort, theirZoneID, theirInstanceID, 0, 12, 12);
					in->SetSysAddr(packet->systemAddress);
					Game::im->AddInstance(in);
				} else {
					const auto& instance = Game::im->FindInstanceWithPrivate(theirZoneID, static_cast<LWOINSTANCEID>(theirInstanceID));
					if (instance) {
						instance->SetSysAddr(packet->systemAddress);
					}
				}
				// It holds its icon answers until it is told the UGC server serves icons
				SendUgcServerStatus(packet->systemAddress);
				break;
			case ServiceType::CHAT:
				chatServerMasterPeerSysAddr = packet->systemAddress;
				break;
			case ServiceType::AUTH:
				authServerMasterPeerSysAddr = packet->systemAddress;
				break;
			case ServiceType::UGC:
				ugcServerMasterPeerSysAddr = packet->systemAddress;
				g_UgcServerRetryDelay = UGC_SERVER_CONNECT_TIMEOUT;
				// Not serving until its first heartbeat says so, which it has until the hang timeout to send
				g_UgcServerHeartbeatAt = std::chrono::steady_clock::now();
				g_IsUgcServerServing = false;
				break;
			default:
				// We just ignore any other server type
				break;
			}

			LOG("Received %s server info, instance: %i port: %i", StringifiedEnum::ToString(theirServerType).data(), theirInstanceID, theirPort);

			break;
		}

		case MessageType::Master::SET_SESSION_KEY: {
			CINSTREAM_SKIP_HEADER;
			LUWString sessionKey;
			inStream.Read(sessionKey);
			LUString username;
			inStream.Read(username);

			// Let the worlds kick any session this login replaces
			if (activeSessions.contains(username.string)) {
				CBITSTREAM;
				BitStreamUtils::WriteHeader(bitStream, ServiceType::MASTER, MessageType::Master::NEW_SESSION_ALERT);
				bitStream.Write(sessionKey);
				bitStream.Write(username);
				SEND_PACKET_BROADCAST;
			}

			activeSessions[username.string] = { sessionKey.string, std::chrono::steady_clock::now() + g_SessionLifetime };
			LOG("Got session key for user %s", username.string.c_str());
			break;
		}

		case MessageType::Master::REQUEST_SESSION_KEY: {
			CINSTREAM_SKIP_HEADER;
			LUWString username;
			inStream.Read(username);
			SystemAddress clientAddress;
			if (!inStream.Read(clientAddress)) {
				LOG("Session key request for %s is missing the client's address", username.GetAsString().c_str());
				break;
			}

			LOG("Requesting session key for %s", username.GetAsString().c_str());

			// Always answer so the world can let go of the client. An empty key means there is no valid session and is always rejected.
			const auto session = activeSessions.find(username.GetAsString());
			const bool isValid = session != activeSessions.end() && std::chrono::steady_clock::now() < session->second.expiration;
			if (!isValid) LOG("%s has no session or it has expired", username.GetAsString().c_str());

			CBITSTREAM;
			BitStreamUtils::WriteHeader(bitStream, ServiceType::MASTER, MessageType::Master::SESSION_KEY_RESPONSE);
			bitStream.Write(LUWString(isValid ? session->second.key : u""));
			bitStream.Write(username);
			bitStream.Write(clientAddress);
			Game::server->Send(bitStream, packet->systemAddress, false);
			break;
		}

		case MessageType::Master::PLAYER_ADDED: {
			CINSTREAM_SKIP_HEADER;

			LWOMAPID theirZoneID = 0;
			LWOINSTANCEID theirInstanceID = 0;

			inStream.Read(theirZoneID);
			inStream.Read(theirInstanceID);

			const auto& instance =
				Game::im->FindInstanceWithPrivate(theirZoneID, theirInstanceID);
			if (instance) {
				instance->AddPlayer(Player());
			} else {
				LOG("Instance missing? What?");
			}
			break;
		}

		case MessageType::Master::PLAYER_REMOVED: {
			CINSTREAM_SKIP_HEADER;

			LWOMAPID theirZoneID = 0;
			LWOINSTANCEID theirInstanceID = 0;

			inStream.Read(theirZoneID);
			inStream.Read(theirInstanceID);

			const auto& instance =
				Game::im->FindInstance(theirZoneID, theirInstanceID);
			if (instance) {
				instance->RemovePlayer(Player());
			}
			break;
		}

		case MessageType::Master::CREATE_PRIVATE_ZONE: {
			CINSTREAM_SKIP_HEADER;

			uint32_t mapId;
			LWOCLONEID cloneId;
			std::string password;

			inStream.Read(mapId);
			inStream.Read(cloneId);

			uint32_t len;
			inStream.Read<uint32_t>(len);
			len = std::min<uint32_t>(len, 50); // cap the master password at 50 characters

			for (uint32_t i = 0; len > i; i++) {
				char character;
				inStream.Read<char>(character);
				password += character;
			}
			const auto& newInst = Game::im->CreatePrivateInstance(mapId, cloneId, password.c_str());
			LOG("Creating private zone %i/%i/%i", newInst->GetMapID(), newInst->GetCloneID(), newInst->GetInstanceID());

			break;
		}

		case MessageType::Master::REQUEST_PRIVATE_ZONE: {
			CINSTREAM_SKIP_HEADER;

			uint64_t requestID = 0;
			uint8_t mythranShift = false;

			std::string password;

			inStream.Read(requestID);
			inStream.Read(mythranShift);

			uint32_t len;
			inStream.Read<uint32_t>(len);
			len = std::min<uint32_t>(len, 50);

			for (uint32_t i = 0; i < len; i++) {
				char character; inStream.Read<char>(character);
				password += character;
			}

			const auto& instance = Game::im->FindPrivateInstance(password.c_str());

			LOG("Join private zone: %llu %d %p", requestID, mythranShift, instance.get());

			if (instance == nullptr) {
				return;
			}

			const auto& zone = instance->GetZoneID();

			MasterPackets::SendZoneTransferResponse(Game::server, packet->systemAddress, requestID, static_cast<bool>(mythranShift), zone.GetMapID(), instance->GetInstanceID(), zone.GetCloneID(), instance->GetIP(), instance->GetPort());

			break;
		}

		case MessageType::Master::WORLD_READY: {
			CINSTREAM_SKIP_HEADER;

			LWOMAPID zoneID;
			LWOINSTANCEID instanceID;

			inStream.Read(zoneID);
			inStream.Read(instanceID);

			LOG("Got world ready %i %i", zoneID, instanceID);

			const auto& instance = Game::im->FindInstanceWithPrivate(zoneID, instanceID);

			if (instance == nullptr) {
				LOG("Failed to find zone to ready");
				return;
			}

			LOG("Ready zone %i", zoneID);
			Game::im->ReadyInstance(instance);
			break;
		}

		case MessageType::Master::UGC_ICON_REQUEST: {
			CINSTREAM_SKIP_HEADER;
			LWOOBJID blueprintId{};
			if (!inStream.Read(blueprintId)) {
				LOG("Failed to read UGC_ICON_REQUEST");
				break;
			}
			UgcRenderer::OnIconRequested(packet->systemAddress, blueprintId);
			break;
		}

		case MessageType::Master::UGC_SERVER_HEARTBEAT: {
			// Only of the UGC server the master knows of: one it stopped waiting for is ignored
			if (packet->systemAddress != ugcServerMasterPeerSysAddr) break;

			CINSTREAM_SKIP_HEADER;
			uint8_t isServing{};
			if (!inStream.Read(isServing)) {
				LOG("Failed to read UGC_SERVER_HEARTBEAT");
				break;
			}

			g_UgcServerHeartbeatAt = std::chrono::steady_clock::now();
			g_IsUgcServerServing = isServing != 0;
			UpdateUgcServerStatus();
			break;
		}

		case MessageType::Master::PREP_ZONE: {
			CINSTREAM_SKIP_HEADER;

			int32_t zoneID;
			inStream.Read(zoneID);
			if (shutdownSequenceStarted) {
				LOG("Shutdown sequence has been started.  Not prepping a new zone.");
				break;
			} else {
				LOG("Prepping zone %i", zoneID);
				Game::im->GetInstance(zoneID, false, 0);
			}
			break;
		}

		case MessageType::Master::AFFIRM_TRANSFER_RESPONSE: {
			CINSTREAM_SKIP_HEADER;

			uint64_t requestID;

			inStream.Read(requestID);

			LOG("Got affirmation of transfer %llu", requestID);

			const auto& instance = Game::im->GetInstanceBySysAddr(packet->systemAddress);

			if (instance == nullptr)
				return;

			Game::im->AffirmTransfer(instance, requestID);
			LOG("Affirmation complete %llu", requestID);
			break;
		}

		case MessageType::Master::SHUTDOWN_RESPONSE: {
			CINSTREAM_SKIP_HEADER;

			const auto& instance = Game::im->GetInstanceBySysAddr(packet->systemAddress);
			LOG("Got shutdown response from %s", packet->systemAddress.ToString());
			if (instance == nullptr) {
				return;
			}

			LOG("Got shutdown response from zone %i clone %i instance %i port %i", instance->GetMapID(), instance->GetCloneID(), instance->GetInstanceID(), instance->GetPort());
			instance->SetIsShuttingDown(true);
			break;
		}

		case MessageType::Master::SHUTDOWN_UNIVERSE: {
			LOG("Received shutdown universe command, shutting down in 10 minutes.");
			Game::universeShutdownRequested = true;
			break;
		}

		default:
			LOG("Unknown master packet ID from server: %i", packet->data[3]);
		}
	}
}

int ShutdownSequence(int32_t signal) {
	if (!Game::logger) return -1;
	LOG("Recieved Signal %d", signal);
	if (shutdownSequenceStarted) {
		LOG("Duplicate Shutdown Sequence");
		return -1;
	}

	if (!Game::im) {
		FinalizeShutdown(EXIT_FAILURE);
	}

	Game::im->SetIsShuttingDown(true);
	shutdownSequenceStarted = true;
	Game::lastSignal = -1;

	{
		CBITSTREAM;
		BitStreamUtils::WriteHeader(bitStream, ServiceType::MASTER, MessageType::Master::SHUTDOWN);
		Game::server->Send(bitStream, UNASSIGNED_SYSTEM_ADDRESS, true);
		LOG("Triggered master shutdown");
	}

	// A server might not be finished spinning up yet, remove all of those here.
	// prune the unready ones before looping over all of them
	Game::im->PruneUnreadyInstances();
	for (const auto& instance : Game::im->GetInstances()) {
		if (!instance) continue;

		instance->SetIsShuttingDown(true);
	}

	LOG("Attempting to shutdown instances, max 60 seconds...");

	auto t = std::chrono::high_resolution_clock::now();
	uint32_t framesSinceShutdownStart = 0;
	constexpr uint32_t maxShutdownTime = 60 * mediumFramerate;
	bool allInstancesShutdown = false;
	while (true) {
		HandlePackets();

		allInstancesShutdown = true;

		for (const auto& instance : Game::im->GetInstances()) {
			if (instance == nullptr) {
				continue;
			}

			if (!instance->GetShutdownComplete()) {
				allInstancesShutdown = false;
			}
		}

		if (allInstancesShutdown && authServerMasterPeerSysAddr == UNASSIGNED_SYSTEM_ADDRESS && chatServerMasterPeerSysAddr == UNASSIGNED_SYSTEM_ADDRESS
			&& ugcServerMasterPeerSysAddr == UNASSIGNED_SYSTEM_ADDRESS) {
			LOG("Finished shutting down MasterServer!");
			break;
		}

		t += std::chrono::milliseconds(mediumFrameDelta);
		std::this_thread::sleep_until(t);

		framesSinceShutdownStart++;

		if (framesSinceShutdownStart == maxShutdownTime) {
			LOG("Finished shutting down by timeout!");
			break;
		}
	}

	return FinalizeShutdown(signal);
}

int32_t FinalizeShutdown(int32_t signal) {
	// Before anything it uses is deleted
	UgcRenderer::Shutdown();

	//Delete our objects here:
	Database::Destroy(g_ServiceName);
	if (Game::config) delete Game::config;
	Game::config = nullptr;
	if (Game::im) delete Game::im;
	Game::im = nullptr;
	if (Game::server) delete Game::server;
	Game::server = nullptr;
	if (Game::logger) delete Game::logger;
	Game::logger = nullptr;

	if (signal != EXIT_SUCCESS) exit(signal);
	return signal;
}

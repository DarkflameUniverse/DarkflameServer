#include "UgcRenderer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <thread>

#ifdef _WIN32
// Keeps windows.h from defining min and max over std::min and std::max
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "MD5.h"

#include "BinaryPathFinder.h"
#include "Database.h"
#include "dConfig.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "Logger.h"
#include "Sd0.h"
#include "UgcFileServer.h"
#include "UgcModularKey.h"

namespace {
	using Clock = std::chrono::steady_clock;

	constexpr auto RETRY_FAILED_AFTER = std::chrono::hours(1);
	// Icons waiting to be made at most. An icon takes cop2 about a tenth of a second.
	constexpr size_t MAX_QUEUED = 256;
	constexpr auto RENDER_TIMEOUT = std::chrono::seconds(60);
	constexpr uint32_t DEFAULT_THREADS = 2;
	// cop2's report is kept to say why a render failed
	constexpr size_t MAX_PROCESS_OUTPUT = 16 * 1024;
	constexpr std::uintmax_t MAX_ICON_SIZE = 4 * 1024 * 1024;
	constexpr std::string_view DDS_MAGIC = "DDS ";

	struct Job {
		LWOOBJID combinationId{};
		std::string modules;
	};

	struct Result {
		LWOOBJID combinationId{};
		bool success{};
		std::string md5;
		uint32_t size{};
		std::string error;
	};

	struct ProcessResult {
		bool finished{}; // False when it was stopped or timed out
		std::optional<int32_t> exitCode; // Not always known: the master reaps its children every frame
		std::string output;
	};

	std::filesystem::path g_RendererPath;
	std::filesystem::path g_ClientPath;
	std::filesystem::path g_OutputDir;
	std::filesystem::path g_ConfigPath;

	// Shared with the worker
	std::thread g_Worker;
	std::mutex g_Mutex;
	std::condition_variable g_WorkAvailable;
	std::deque<Job> g_Jobs;
	std::vector<Result> g_Results;
	std::atomic_bool g_Stop{};

	// Main thread only
	bool g_Running{};
	std::set<LWOOBJID> g_Queued;
	std::map<LWOOBJID, Clock::time_point> g_FailedUntil;

	std::filesystem::path FromConfig(const std::string& value) {
		const std::filesystem::path path = value;
		return path.is_absolute() ? path : BinaryPathFinder::GetBinaryDir() / path;
	}

	void AppendOutput(ProcessResult& result, const char* data, const size_t size) {
		const auto room = MAX_PROCESS_OUTPUT - std::min(result.output.size(), MAX_PROCESS_OUTPUT);
		result.output.append(data, std::min(size, room));
	}

#ifdef _WIN32
	ProcessResult RunProcess(const std::vector<std::string>& arguments) {
		ProcessResult result;

		// Every argument quoted: the paths may have spaces, and none of them has quotes
		std::string commandLine;
		for (const auto& argument : arguments) {
			if (!commandLine.empty()) commandLine += ' ';
			commandLine += '"' + argument + '"';
		}

		SECURITY_ATTRIBUTES attributes{ .nLength = sizeof(SECURITY_ATTRIBUTES), .lpSecurityDescriptor = nullptr, .bInheritHandle = TRUE };
		HANDLE readPipe{};
		HANDLE writePipe{};
		if (!CreatePipe(&readPipe, &writePipe, &attributes, 0)) {
			result.output = "failed to create a pipe";
			return result;
		}
		SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

		STARTUPINFOA startup{};
		startup.cb = sizeof(startup);
		startup.dwFlags = STARTF_USESTDHANDLES;
		startup.hStdInput = nullptr;
		startup.hStdOutput = writePipe;
		startup.hStdError = writePipe;
		PROCESS_INFORMATION process{};
		const bool started = CreateProcessA(nullptr, commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
		CloseHandle(writePipe);
		if (!started) {
			CloseHandle(readPipe);
			result.output = "failed to start " + arguments.front();
			return result;
		}

		const auto deadline = Clock::now() + RENDER_TIMEOUT;
		char buffer[4096];
		while (true) {
			DWORD available = 0;
			if (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
				DWORD count = 0;
				if (ReadFile(readPipe, buffer, sizeof(buffer), &count, nullptr) && count > 0) AppendOutput(result, buffer, count);
				continue;
			}

			if (WaitForSingleObject(process.hProcess, 50) == WAIT_OBJECT_0) {
				// Whatever it wrote last
				DWORD count = 0;
				while (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &available, nullptr) && available > 0
					&& ReadFile(readPipe, buffer, sizeof(buffer), &count, nullptr) && count > 0) {
					AppendOutput(result, buffer, count);
				}
				DWORD exitCode = 0;
				if (GetExitCodeProcess(process.hProcess, &exitCode)) result.exitCode = static_cast<int32_t>(exitCode);
				result.finished = true;
				break;
			}

			if (g_Stop || Clock::now() >= deadline) {
				TerminateProcess(process.hProcess, 1);
				WaitForSingleObject(process.hProcess, INFINITE);
				break;
			}
		}

		CloseHandle(readPipe);
		CloseHandle(process.hProcess);
		CloseHandle(process.hThread);
		return result;
	}
#else
	ProcessResult RunProcess(const std::vector<std::string>& arguments) {
		ProcessResult result;

		// Built before forking: the child may only exec
		std::vector<std::vector<char>> argumentBuffers;
		for (const auto& argument : arguments) {
			argumentBuffers.emplace_back(argument.begin(), argument.end());
			argumentBuffers.back().push_back('\0');
		}
		std::vector<char*> argv;
		for (auto& buffer : argumentBuffers) argv.push_back(buffer.data());
		argv.push_back(nullptr);

		int pipeFds[2]{};
		if (pipe(pipeFds) != 0) {
			result.output = "failed to create a pipe";
			return result;
		}
		fcntl(pipeFds[0], F_SETFD, FD_CLOEXEC);
		fcntl(pipeFds[1], F_SETFD, FD_CLOEXEC);
		const int devNull = open("/dev/null", O_RDONLY | O_CLOEXEC);

		const pid_t pid = fork();
		if (pid == 0) {
			if (devNull >= 0) dup2(devNull, STDIN_FILENO);
			dup2(pipeFds[1], STDOUT_FILENO);
			dup2(pipeFds[1], STDERR_FILENO);
			execv(argv.front(), argv.data());
			_exit(127);
		}

		close(pipeFds[1]);
		if (devNull >= 0) close(devNull);
		if (pid < 0) {
			close(pipeFds[0]);
			result.output = "failed to start " + arguments.front();
			return result;
		}

		// The master reaps every child each frame, so the end of the render is when it closes its output
		const auto deadline = Clock::now() + RENDER_TIMEOUT;
		char buffer[4096];
		bool killed = false;
		while (true) {
			// It still has its output open, so it hasn't exited and pid is still its
			if (g_Stop || Clock::now() >= deadline) {
				kill(pid, SIGKILL);
				killed = true;
				break;
			}

			pollfd readable{ .fd = pipeFds[0], .events = POLLIN, .revents = 0 };
			const auto ready = poll(&readable, 1, 100);
			if (ready == 0 || (ready < 0 && errno == EINTR)) continue;
			if (ready < 0) {
				kill(pid, SIGKILL);
				killed = true;
				break;
			}

			const auto count = read(pipeFds[0], buffer, sizeof(buffer));
			if (count < 0 && errno == EINTR) continue;
			if (count <= 0) break;
			AppendOutput(result, buffer, static_cast<size_t>(count));
		}
		close(pipeFds[0]);

		// Its exit code, unless the master's frame reaped it first
		for (int32_t attempt = 0; attempt < 20; attempt++) {
			int status = 0;
			const auto reaped = waitpid(pid, &status, WNOHANG);
			if (reaped == pid) {
				if (WIFEXITED(status)) result.exitCode = WEXITSTATUS(status);
				break;
			}
			if (reaped < 0) break;
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		}

		result.finished = !killed;
		return result;
	}
#endif

	std::string LastLine(const std::string& output) {
		auto end = output.find_last_not_of("\r\n");
		if (end == std::string::npos) return "no output";
		const auto start = output.find_last_of('\n', end);
		return output.substr(start == std::string::npos ? 0 : start + 1, end - (start == std::string::npos ? 0 : start + 1) + 1);
	}

	void Render(const Job& job, Result& result) {
		const auto iconPath = UgcFileServer::IconPath(g_OutputDir, true, job.combinationId);
		const auto folder = iconPath.parent_path();
		std::error_code error;
		std::filesystem::create_directories(folder, error);
		if (error) {
			result.error = "failed to create " + folder.string() + ": " + error.message();
			return;
		}

		const auto renderedPath = folder / "icon.rendering.dds";
		auto arguments = UgcRenderer::RenderArguments(job.modules, g_ClientPath.string(), renderedPath.string(), g_ConfigPath.string());
		if (arguments.empty()) {
			result.error = "its modules can't be read: " + job.modules;
			return;
		}
		arguments.insert(arguments.begin(), g_RendererPath.string());
		std::filesystem::remove(renderedPath, error);

		const auto process = RunProcess(arguments);
		if (!process.finished) {
			result.error = g_Stop ? "stopped" : "cop2 timed out";
			std::filesystem::remove(renderedPath, error);
			return;
		}
		if (process.exitCode && *process.exitCode != 0) {
			result.error = "cop2 exited with " + std::to_string(*process.exitCode) + ": " + LastLine(process.output);
			std::filesystem::remove(renderedPath, error);
			return;
		}

		const auto size = std::filesystem::file_size(renderedPath, error);
		if (error || size <= DDS_MAGIC.size() || size > MAX_ICON_SIZE) {
			result.error = "cop2 made no icon: " + LastLine(process.output);
			std::filesystem::remove(renderedPath, error);
			return;
		}

		std::string icon(size, '\0');
		{
			std::ifstream file(renderedPath, std::ios::binary);
			if (!file.read(icon.data(), static_cast<std::streamsize>(icon.size()))) {
				result.error = "failed to read " + renderedPath.string();
				return;
			}
		}
		std::filesystem::remove(renderedPath, error);
		if (!icon.starts_with(DDS_MAGIC)) {
			result.error = "cop2 made something that isn't a DDS";
			return;
		}

		MD5 md5;
		md5.update(icon.data(), static_cast<MD5::size_type>(icon.size()));
		md5.finalize();

		// Written beside it and renamed, so a half written icon is never served
		// Started from an empty sd0, which reads without logging (this isn't the main thread)
		std::istringstream empty(std::string(Sd0::SD0_HEADER, std::char_traits<char>::length(Sd0::SD0_HEADER)));
		Sd0 sd0(empty);
		sd0.FromData(reinterpret_cast<const uint8_t*>(icon.data()), icon.size());
		const auto compressed = sd0.GetAsStream().str();
		auto writingPath = iconPath;
		writingPath += ".writing";
		{
			std::ofstream file(writingPath, std::ios::binary | std::ios::trunc);
			if (!file.write(compressed.data(), static_cast<std::streamsize>(compressed.size()))) {
				result.error = "failed to write " + writingPath.string();
				return;
			}
		}
		std::filesystem::rename(writingPath, iconPath, error);
		if (error) {
			result.error = "failed to move the icon to " + iconPath.string() + ": " + error.message();
			return;
		}

		result.success = true;
		result.md5 = md5.hexdigest();
		result.size = static_cast<uint32_t>(icon.size());
	}

	void WorkerLoop() {
		while (true) {
			Job job;
			{
				std::unique_lock lock(g_Mutex);
				g_WorkAvailable.wait(lock, []() { return g_Stop || !g_Jobs.empty(); });
				if (g_Stop) return;
				job = std::move(g_Jobs.front());
				g_Jobs.pop_front();
			}

			Result result{ .combinationId = job.combinationId };
			try {
				Render(job, result);
			} catch (const std::exception& exception) {
				result.success = false;
				result.error = exception.what();
			}

			std::scoped_lock lock(g_Mutex);
			g_Results.push_back(std::move(result));
		}
	}
}

std::vector<std::string> UgcRenderer::RenderArguments(const std::string& modules, const std::string& clientPath, const std::string& outputPath, const std::string& configPath) {
	// Rebuilt from the LOTs, so nothing but numbers from the database reaches cop2. cop2 doesn't mind their order.
	auto lots = UgcModularKey::Lots(modules);
	std::ranges::sort(lots);
	const auto duplicates = std::ranges::unique(lots);
	lots.erase(duplicates.begin(), duplicates.end());
	if (lots.empty()) return {};

	std::string modulesArgument;
	for (const auto lot : lots) {
		if (!modulesArgument.empty()) modulesArgument += '+';
		modulesArgument += "1:" + std::to_string(lot);
	}

	return { "render", "--modules", modulesArgument, "--client", clientPath, "--output", outputPath, "--config", configPath, "--replace" };
}

bool UgcRenderer::Startup() {
	const auto rendererPath = Game::config->GetValue("ugc_renderer_path");
	if (rendererPath.empty()) return false;

	g_RendererPath = FromConfig(rendererPath);
	if (!std::filesystem::exists(g_RendererPath)) {
		LOG("The UGC renderer %s does not exist, car and rocket icons will not be made", g_RendererPath.string().c_str());
		return false;
	}

	const auto clientPath = Game::config->GetValue("client_location");
	if (clientPath.empty()) {
		LOG("client_location is not set, car and rocket icons will not be made");
		return false;
	}
	g_ClientPath = FromConfig(clientPath);

	g_OutputDir = UgcFileServer::OutputDir();
	std::error_code error;
	std::filesystem::create_directories(g_OutputDir, error);
	if (error) {
		LOG("Failed to create %s, car and rocket icons will not be made: %s", g_OutputDir.string().c_str(), error.message().c_str());
		return false;
	}

	// The icon renderer always runs on the CPU. This keeps the rest of cop2 there too.
	const auto threads = GeneralUtils::TryParse<uint32_t>(Game::config->GetValue("ugc_renderer_threads")).value_or(DEFAULT_THREADS);
	g_ConfigPath = g_OutputDir / "cop2.toml";
	{
		std::ofstream config(g_ConfigPath, std::ios::trunc);
		config << "backend = \"cpu\"\nthreads = " << threads << '\n';
		if (!config) {
			LOG("Failed to write %s, car and rocket icons will not be made", g_ConfigPath.string().c_str());
			return false;
		}
	}

	g_Stop = false;
	g_Worker = std::thread(WorkerLoop);
	g_Running = true;
	LOG("Making car and rocket icons with %s", g_RendererPath.string().c_str());
	return true;
}

void UgcRenderer::OnIconRequested(const LWOOBJID blueprintId) {
	if (!g_Running) return;

	// Only cars and rockets are made here
	const auto build = Database::Get()->GetUgcBuild(blueprintId);
	if (!build) return;

	auto combinationId = build->combinationId;
	if (combinationId == 0) {
		// Built before combinations were recorded
		combinationId = UgcModularKey::CombinationId(build->modules);
		Database::Get()->SetModularBuildCombination(blueprintId, combinationId);
	}
	if (combinationId == UgcModularKey::NO_COMBINATION || g_Queued.contains(combinationId)) return;

	const auto now = Clock::now();
	if (const auto failed = g_FailedUntil.find(combinationId); failed != g_FailedUntil.end()) {
		if (now < failed->second) return;
		g_FailedUntil.erase(failed);
	}

	// Another build of the same modules may have had it made already
	if (Database::Get()->GetUgcFileChecksum(blueprintId, "icon.dds")) return;

	if (g_Queued.size() >= MAX_QUEUED) {
		LOG("Too many icons are waiting to be made, not making the icon of build %llu", blueprintId);
		return;
	}

	g_Queued.insert(combinationId);
	{
		std::scoped_lock lock(g_Mutex);
		g_Jobs.push_back({ .combinationId = combinationId, .modules = build->modules });
	}
	g_WorkAvailable.notify_one();
	LOG_DEBUG("Making the icon of combination %llu for build %llu", combinationId, blueprintId);
}

void UgcRenderer::Update() {
	if (!g_Running) return;

	std::vector<Result> results;
	{
		std::scoped_lock lock(g_Mutex);
		results.swap(g_Results);
	}

	const auto now = Clock::now();
	for (const auto& result : results) {
		g_Queued.erase(result.combinationId);
		if (result.success) {
			Database::Get()->SetUgcFileChecksum(IUgc::eFileOwner::COMBINATION, result.combinationId, "icon.dds", result.md5, result.size);
			LOG_DEBUG("Made the icon of combination %llu: %s, %u bytes", result.combinationId, result.md5.c_str(), result.size);
		} else {
			g_FailedUntil[result.combinationId] = now + RETRY_FAILED_AFTER;
			LOG("Failed to make the icon of combination %llu: %s", result.combinationId, result.error.c_str());
		}
	}
}

void UgcRenderer::Shutdown() {
	if (!g_Running) return;

	{
		std::scoped_lock lock(g_Mutex);
		g_Stop = true;
		g_Jobs.clear();
	}
	g_WorkAvailable.notify_all();
	if (g_Worker.joinable()) g_Worker.join();
	g_Running = false;
}

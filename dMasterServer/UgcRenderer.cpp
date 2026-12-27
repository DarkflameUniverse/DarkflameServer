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

#include "BitStream.h"
#include "MD5.h"
#include "RakNetTypes.h"

#include "BinaryPathFinder.h"
#include "BitStreamUtils.h"
#include "Database.h"
#include "dConfig.h"
#include "dServer.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "Logger.h"
#include "MessageType/Master.h"
#include "Sd0.h"
#include "UgcIconStore.h"
#include "UgcModularKey.h"

namespace {
	using Clock = std::chrono::steady_clock;

	constexpr auto RETRY_FAILED_AFTER = std::chrono::hours(1);
	// Combinations waiting to be made at most. An icon takes about a tenth of a second.
	constexpr size_t MAX_QUEUED = 256;
	// Requests waiting for one combination at most. Each world asks once per blueprint.
	constexpr size_t MAX_WAITERS = 1024;
	constexpr auto RENDER_TIMEOUT = std::chrono::seconds(60);
	constexpr uint32_t DEFAULT_THREADS = 2;
	// The renderer's report is kept to say why a render failed
	constexpr size_t MAX_PROCESS_OUTPUT = 16 * 1024;
	constexpr std::uintmax_t MAX_ICON_SIZE = 4 * 1024 * 1024;
	constexpr std::string_view DDS_MAGIC = "DDS ";

	struct Job {
		LWOOBJID combinationId{};
		std::string modules;
	};

	// Made on the worker. The icon is stored on the main thread, which may log.
	struct Result {
		LWOOBJID combinationId{};
		bool success{};
		std::string icon; // The DDS
		std::string md5;
		std::string error;
	};

	struct ProcessResult {
		bool finished{}; // False when it was stopped or timed out
		std::optional<int32_t> exitCode; // Unknown when it can't be waited for
		std::string output;
	};

	// A world waiting for the icon of a combination
	struct Waiter {
		SystemAddress world;
		LWOOBJID blueprintId{};
	};

	std::filesystem::path g_RendererPath;
	std::filesystem::path g_ClientPath;
	std::filesystem::path g_OutputDir;
	// Where the renderer renders, so a combination's folder is only made once its icon is
	std::filesystem::path g_RenderingDir;
	std::filesystem::path g_ConfigPath;

	// Shared with the worker
	std::thread g_Worker;
	std::mutex g_Mutex;
	std::condition_variable g_WorkAvailable;
	std::deque<Job> g_Jobs;
	std::vector<Result> g_Results;
	std::atomic_bool g_Stop{};

#ifndef _WIN32
	// The renderer running and, once the master reaped it, its status. Shared with the main thread, which reaps every child.
	std::mutex g_ChildMutex;
	std::map<pid_t, std::optional<int32_t>> g_RendererStatuses;
#endif

	// Main thread only
	bool g_Running{};
	// The combinations being made and who waits for them
	std::map<LWOOBJID, std::vector<Waiter>> g_Waiters;
	std::map<LWOOBJID, Clock::time_point> g_FailedUntil;

	std::filesystem::path FromConfig(const std::string& value) {
		const std::filesystem::path path = value;
		return path.is_absolute() ? path : BinaryPathFinder::GetBinaryDir() / path;
	}

	void SendIconResponse(const SystemAddress& world, const LWOOBJID blueprintId, const bool made) {
		RakNet::BitStream bitStream;
		BitStreamUtils::WriteHeader(bitStream, ServiceType::MASTER, MessageType::Master::UGC_ICON_RESPONSE);
		bitStream.Write(blueprintId);
		bitStream.Write<uint8_t>(made);
		Game::server->Send(bitStream, world, false);
	}

	void AppendOutput(ProcessResult& result, const char* data, const size_t size) {
		const auto room = MAX_PROCESS_OUTPUT - std::min(result.output.size(), MAX_PROCESS_OUTPUT);
		result.output.append(data, std::min(size, room));
	}

#ifdef _WIN32
	ProcessResult RunProcess(const std::vector<std::string>& arguments) {
		ProcessResult result;

		std::string commandLine;
		for (const auto& argument : arguments) {
			if (!commandLine.empty()) commandLine += ' ';
			commandLine += UgcRenderer::QuoteWindowsArgument(argument);
		}

		SECURITY_ATTRIBUTES attributes{ .nLength = sizeof(SECURITY_ATTRIBUTES), .lpSecurityDescriptor = nullptr, .bInheritHandle = TRUE };
		HANDLE readPipe{};
		HANDLE writePipe{};
		if (!CreatePipe(&readPipe, &writePipe, &attributes, 0)) {
			result.output = "failed to create a pipe";
			return result;
		}
		SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

		// The renderer inherits its output and nothing else of the master's, such as its sockets
		SIZE_T attributeListSize = 0;
		InitializeProcThreadAttributeList(nullptr, 1, 0, &attributeListSize);
		std::vector<uint8_t> attributeListBuffer(attributeListSize);
		auto* const attributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeListBuffer.data());
		HANDLE inheritedHandles[] = { writePipe };
		if (!InitializeProcThreadAttributeList(attributeList, 1, 0, &attributeListSize)) {
			CloseHandle(readPipe);
			CloseHandle(writePipe);
			result.output = "failed to create the process attributes";
			return result;
		}
		const bool hasHandleList = UpdateProcThreadAttribute(attributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inheritedHandles, sizeof(inheritedHandles), nullptr, nullptr);

		STARTUPINFOEXA startup{};
		startup.StartupInfo.cb = sizeof(startup);
		startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
		startup.StartupInfo.hStdInput = nullptr;
		startup.StartupInfo.hStdOutput = writePipe;
		startup.StartupInfo.hStdError = writePipe;
		startup.lpAttributeList = attributeList;
		PROCESS_INFORMATION process{};
		// Started suspended, so it is in its job before it can start anything
		const bool started = hasHandleList && CreateProcessA(arguments.front().c_str(), commandLine.data(), nullptr, nullptr, TRUE,
			CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &startup.StartupInfo, &process);
		DeleteProcThreadAttributeList(attributeList);
		CloseHandle(writePipe);
		if (!started) {
			CloseHandle(readPipe);
			result.output = "failed to start " + arguments.front();
			return result;
		}

		// Its job holds it and anything it starts, so they are stopped together, as its process group is on Linux.
		// Closing the job stops whatever is left in it.
		HANDLE job = CreateJobObjectA(nullptr, nullptr);
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION jobLimits{};
		jobLimits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jobLimits, sizeof(jobLimits))
			|| !AssignProcessToJobObject(job, process.hProcess)) {
			TerminateProcess(process.hProcess, 1);
			WaitForSingleObject(process.hProcess, INFINITE);
			if (job) CloseHandle(job);
			CloseHandle(readPipe);
			CloseHandle(process.hProcess);
			CloseHandle(process.hThread);
			result.output = "failed to put " + arguments.front() + " in a job";
			return result;
		}
		ResumeThread(process.hThread);

		const auto deadline = Clock::now() + RENDER_TIMEOUT;
		char buffer[4096]{};
		while (true) {
			// Checked first, so output that never stops can't keep it running
			if (g_Stop || Clock::now() >= deadline) {
				TerminateJobObject(job, 1);
				WaitForSingleObject(process.hProcess, INFINITE);
				break;
			}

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
		}

		CloseHandle(job);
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

		// Closed on exec, so the servers the master starts don't keep its write end open
		int pipeFds[2]{};
#ifdef __linux__
		if (pipe2(pipeFds, O_CLOEXEC) != 0) {
			result.output = "failed to create a pipe";
			return result;
		}
#else
		if (pipe(pipeFds) != 0) {
			result.output = "failed to create a pipe";
			return result;
		}
		// Not atomic here: a server started in between keeps the write end, and this render then runs to its timeout
		fcntl(pipeFds[0], F_SETFD, FD_CLOEXEC);
		fcntl(pipeFds[1], F_SETFD, FD_CLOEXEC);
#endif
		const int devNull = open("/dev/null", O_RDONLY | O_CLOEXEC);

		pid_t pid{};
		{
			// Held until the renderer is recorded. The master's reaper looks a child up under it after reaping it, so it
			// keeps the status of a renderer it reaps at once.
			std::scoped_lock lock(g_ChildMutex);
			pid = fork();
			if (pid == 0) {
				// Its own process group, so it and anything it starts are stopped together
				setpgid(0, 0);
				if (devNull >= 0) dup2(devNull, STDIN_FILENO);
				dup2(pipeFds[1], STDOUT_FILENO);
				dup2(pipeFds[1], STDERR_FILENO);
				execv(argv.front(), argv.data());
				_exit(127);
			}
			if (pid > 0) g_RendererStatuses.emplace(pid, std::nullopt);
		}

		close(pipeFds[1]);
		if (devNull >= 0) close(devNull);
		if (pid < 0) {
			close(pipeFds[0]);
			result.output = "failed to start " + arguments.front();
			return result;
		}
		// Also here, so the group exists whichever of the two runs first
		setpgid(pid, pid);

		// Its output is read until it closes, then it is waited for
		const auto deadline = Clock::now() + RENDER_TIMEOUT;
		char buffer[4096]{};
		bool killed = false;
		const auto killGroup = [pid, &killed]() {
			// The group, never the pid alone: the renderer may have exited and been reaped, and its pid reused.
			// A group's id isn't reused while any process is in it, and once none is this finds nothing.
			kill(-pid, SIGKILL);
			killed = true;
		};
		while (true) {
			if (g_Stop || Clock::now() >= deadline) {
				killGroup();
				break;
			}

			pollfd readable{ .fd = pipeFds[0], .events = POLLIN, .revents = 0 };
			const auto ready = poll(&readable, 1, 100);
			if (ready == 0 || (ready < 0 && errno == EINTR)) continue;
			if (ready < 0) {
				killGroup();
				break;
			}

			const auto count = read(pipeFds[0], buffer, sizeof(buffer));
			if (count < 0 && errno == EINTR) continue;
			if (count <= 0) break;
			AppendOutput(result, buffer, static_cast<size_t>(count));
		}
		close(pipeFds[0]);

		// Its status, from here or from the master's reaper if that got it first. Its output closing doesn't mean it
		// exited, so it is still stopped at the deadline.
		std::optional<int32_t> status;
		while (!status) {
			int32_t reapedStatus = 0;
			const auto reaped = waitpid(pid, &reapedStatus, WNOHANG);
			if (reaped == pid) {
				status = reapedStatus;
				break;
			}
			if (reaped < 0) {
				std::scoped_lock lock(g_ChildMutex);
				status = g_RendererStatuses[pid];
				// Reaped by the master, which records it right after
				if (status) break;
			}
			if (!killed && (g_Stop || Clock::now() >= deadline)) killGroup();
			if (killed && Clock::now() >= deadline + std::chrono::seconds(1)) break;
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
		}
		{
			std::scoped_lock lock(g_ChildMutex);
			g_RendererStatuses.erase(pid);
		}

		if (status) {
			if (WIFEXITED(*status)) result.exitCode = WEXITSTATUS(*status);
			else if (WIFSIGNALED(*status)) result.exitCode = 128 + WTERMSIG(*status);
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

	// Runs the renderer to render a combination's icon to renderedPath and reads it back. Worker thread: nothing here logs.
	void RenderTo(const Job& job, const std::filesystem::path& renderedPath, Result& result) {
		auto arguments = UgcRenderer::RenderArguments(job.modules, g_ClientPath.string(), renderedPath.string(), g_ConfigPath.string());
		if (arguments.empty()) {
			result.error = "its modules can't be read: " + job.modules;
			return;
		}
		arguments.insert(arguments.begin(), g_RendererPath.string());

		const auto process = RunProcess(arguments);
		if (!process.finished) {
			result.error = g_Stop ? "stopped" : "the renderer timed out";
			return;
		}
		// Only a renderer known to have succeeded is trusted with its file, which a failed one may have left half written
		if (!process.exitCode) {
			result.error = "the renderer's exit is unknown: " + LastLine(process.output);
			return;
		}
		if (*process.exitCode != 0) {
			result.error = "the renderer exited with " + std::to_string(*process.exitCode) + ": " + LastLine(process.output);
			return;
		}

		std::error_code error;
		const auto size = std::filesystem::file_size(renderedPath, error);
		if (error || size <= DDS_MAGIC.size() || size > MAX_ICON_SIZE) {
			result.error = "the renderer made no icon: " + LastLine(process.output);
			return;
		}

		std::string icon(size, '\0');
		std::ifstream file(renderedPath, std::ios::binary);
		if (!file.read(icon.data(), static_cast<std::streamsize>(icon.size()))) {
			result.error = "failed to read " + renderedPath.string();
			return;
		}
		if (!icon.starts_with(DDS_MAGIC)) {
			result.error = "the renderer made something that isn't a DDS";
			return;
		}

		MD5 md5;
		md5.update(icon.data(), static_cast<MD5::size_type>(icon.size()));
		md5.finalize();

		result.success = true;
		result.md5 = md5.hexdigest();
		result.icon = std::move(icon);
	}

	void Render(const Job& job, Result& result) {
		const auto renderedPath = g_RenderingDir / (std::to_string(job.combinationId) + ".dds");
		std::error_code error;
		std::filesystem::remove(renderedPath, error);
		RenderTo(job, renderedPath, result);
		std::filesystem::remove(renderedPath, error);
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

	/**
	 * Stores a combination's icon where the UgcServer serves it. Main thread.
	 * @return Why it couldn't be stored, nothing when it was
	 */
	std::optional<std::string> StoreIcon(const LWOOBJID combinationId, const std::string& icon) {
		// Started from an empty sd0
		std::istringstream empty(std::string(Sd0::SD0_HEADER, std::char_traits<char>::length(Sd0::SD0_HEADER)));
		Sd0 sd0(empty);
		sd0.FromData(reinterpret_cast<const uint8_t*>(icon.data()), icon.size());
		// FromData stops at a chunk it fails to compress, so the whole icon has to be in it
		if (sd0.GetAsStringUncompressed() != icon) return "failed to compress it";
		const auto compressed = sd0.GetAsStream().str();

		const auto iconPath = UgcIconStore::IconPath(g_OutputDir, true, combinationId);
		std::error_code error;
		std::filesystem::create_directories(iconPath.parent_path(), error);
		if (error) return "failed to create " + iconPath.parent_path().string() + ": " + error.message();

		// Written beside it and renamed, so a half written icon is never served
		auto writingPath = iconPath;
		writingPath += ".writing";
		{
			std::ofstream file(writingPath, std::ios::binary | std::ios::trunc);
			if (!file.write(compressed.data(), static_cast<std::streamsize>(compressed.size()))) return "failed to write " + writingPath.string();
		}
		std::filesystem::rename(writingPath, iconPath, error);
		if (error) return "failed to move it to " + iconPath.string() + ": " + error.message();

		return std::nullopt;
	}
}

std::vector<std::string> UgcRenderer::RenderArguments(const std::string& modules, const std::string& clientPath, const std::string& outputPath, const std::string& configPath) {
	// Rebuilt from the LOTs, so nothing but numbers from the database reaches the renderer. Sorted, so a combination is always rendered the same way.
	auto lots = UgcModularKey::Lots(modules);
	if (!lots || lots->empty()) return {};
	std::ranges::sort(*lots);

	std::string modulesArgument;
	for (const auto lot : *lots) {
		if (!modulesArgument.empty()) modulesArgument += '+';
		modulesArgument += "1:" + std::to_string(lot);
	}

	return { "render", "--modules", modulesArgument, "--client", clientPath, "--output", outputPath, "--config", configPath, "--replace" };
}

std::string UgcRenderer::QuoteWindowsArgument(const std::string& argument) {
	// Backslashes are only special before a quote: there they are doubled, and a quote of the argument gets one more
	std::string quoted = "\"";
	size_t backslashes = 0;
	for (const char c : argument) {
		if (c == '\\') {
			backslashes++;
			continue;
		}

		if (c == '"') {
			quoted.append(backslashes * 2 + 1, '\\');
		} else {
			quoted.append(backslashes, '\\');
		}
		quoted += c;
		backslashes = 0;
	}
	// Before the closing quote
	quoted.append(backslashes * 2, '\\');
	quoted += '"';
	return quoted;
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

	g_OutputDir = UgcIconStore::OutputDir();
	g_RenderingDir = g_OutputDir / "rendering";
	std::error_code error;
	std::filesystem::create_directories(g_RenderingDir, error);
	if (error) {
		LOG("Failed to create %s, car and rocket icons will not be made: %s", g_RenderingDir.string().c_str(), error.message().c_str());
		return false;
	}

	// The icon renderer always runs on the CPU. This keeps the rest of the renderer there too.
	const auto threads = GeneralUtils::TryParse<uint32_t>(Game::config->GetValue("ugc_renderer_threads")).value_or(DEFAULT_THREADS);
	g_ConfigPath = g_OutputDir / "renderer.toml";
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

void UgcRenderer::OnIconRequested(const SystemAddress& world, const LWOOBJID blueprintId) {
	if (!g_Running) {
		SendIconResponse(world, blueprintId, false);
		return;
	}

	// Only cars and rockets are made here
	const auto build = Database::Get()->GetUgcBuild(blueprintId);
	if (!build) {
		SendIconResponse(world, blueprintId, false);
		return;
	}

	auto combinationId = build->combinationId;
	if (combinationId == 0) {
		// Built before combinations were recorded
		combinationId = UgcModularKey::CombinationId(build->modules);
		Database::Get()->SetModularBuildCombination(blueprintId, combinationId);
	}
	if (combinationId == UgcModularKey::NO_COMBINATION) {
		SendIconResponse(world, blueprintId, false);
		return;
	}

	// Already being made: answered with the others
	if (const auto waiting = g_Waiters.find(combinationId); waiting != g_Waiters.end()) {
		if (waiting->second.size() >= MAX_WAITERS) {
			SendIconResponse(world, blueprintId, false);
			return;
		}
		waiting->second.push_back({ .world = world, .blueprintId = blueprintId });
		return;
	}

	const auto now = Clock::now();
	if (const auto failed = g_FailedUntil.find(combinationId); failed != g_FailedUntil.end()) {
		if (now < failed->second) {
			SendIconResponse(world, blueprintId, false);
			return;
		}
		g_FailedUntil.erase(failed);
	}

	// Another build of the same modules may have had it made already. One whose file was deleted is made again.
	if (const auto checksum = Database::Get()->GetUgcFileChecksum(blueprintId, "icon.dds")) {
		std::error_code error;
		if (std::filesystem::is_regular_file(UgcIconStore::IconPath(g_OutputDir, checksum->owner == IUgc::eFileOwner::COMBINATION, checksum->storageId), error)) {
			SendIconResponse(world, blueprintId, true);
			return;
		}
		LOG("The icon of combination %llu was deleted, making it again", combinationId);
	}

	if (g_Waiters.size() >= MAX_QUEUED) {
		LOG("Too many icons are waiting to be made, not making the icon of build %llu", blueprintId);
		SendIconResponse(world, blueprintId, false);
		return;
	}

	g_Waiters[combinationId].push_back({ .world = world, .blueprintId = blueprintId });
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
		bool made = false;
		if (!result.success) {
			LOG("Failed to make the icon of combination %llu: %s", result.combinationId, result.error.c_str());
		} else if (const auto error = StoreIcon(result.combinationId, result.icon)) {
			LOG("Failed to store the icon of combination %llu: %s", result.combinationId, error->c_str());
		} else {
			const auto size = static_cast<uint32_t>(result.icon.size());
			Database::Get()->SetUgcFileChecksum(IUgc::eFileOwner::COMBINATION, result.combinationId, "icon.dds", result.md5, size);
			LOG_DEBUG("Made the icon of combination %llu: %s, %u bytes", result.combinationId, result.md5.c_str(), size);
			made = true;
		}
		if (!made) g_FailedUntil[result.combinationId] = now + RETRY_FAILED_AFTER;

		const auto waiting = g_Waiters.find(result.combinationId);
		if (waiting == g_Waiters.end()) continue;
		for (const auto& waiter : waiting->second) SendIconResponse(waiter.world, waiter.blueprintId, made);
		g_Waiters.erase(waiting);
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

#ifndef _WIN32
void UgcRenderer::OnChildReaped(const int32_t pid, const int32_t status) {
	std::scoped_lock lock(g_ChildMutex);
	const auto renderer = g_RendererStatuses.find(pid);
	// Only its first: the pid of a renderer reaped and not yet erased may already be another child's
	if (renderer != g_RendererStatuses.end() && !renderer->second) renderer->second = status;
}
#endif

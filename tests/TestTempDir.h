#ifndef TESTTEMPDIR_H
#define TESTTEMPDIR_H

// A scratch folder that belongs to one test in one process, so two test runs at the same time
// (ctest -j, or two checkouts testing together) never share or delete each other's files.
//
// The folder is <temp>/dlu_<label>_<test>_<pid>_<random>, made new (an existing one is never reused)
// and removed with everything in it when the object goes away. Nothing outside it is ever removed.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

class TestTempDir {
public:
	// label: a short name for what the folder is for. The running test's name is added on its own.
	explicit TestTempDir(const std::string& label = "test") {
		std::string name = Sanitize(label);
		if (const auto* info = ::testing::UnitTest::GetInstance()->current_test_info()) {
			name += "_" + Sanitize(info->test_suite_name()) + "_" + Sanitize(info->name());
		}
		// Keep the whole name well inside the path limits of every platform
		if (name.size() > 80) name.resize(80);

		const auto base = std::filesystem::temp_directory_path();
		static std::atomic<uint32_t> counter{ 0 };
		std::random_device device;
		for (int attempt = 0; attempt < 100; attempt++) {
			const uint64_t random = (static_cast<uint64_t>(device()) << 32) ^ device()
				^ static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
			const auto candidate = base / ("dlu_" + name + "_" + std::to_string(ProcessId()) + "_" + std::to_string(counter++) + "_" + ToHex(random));
			std::error_code error;
			// create_directory reports false (without an error) when the folder already exists: pick another name
			if (std::filesystem::create_directory(candidate, error) && !error) {
				m_Path = candidate;
				return;
			}
		}
		ADD_FAILURE() << "Could not make a unique temporary folder under " << base.string();
	}

	~TestTempDir() {
		// Only ever the folder this object made
		if (m_Path.empty()) return;
		std::error_code error;
		std::filesystem::remove_all(m_Path, error);
	}

	TestTempDir(const TestTempDir&) = delete;
	TestTempDir& operator=(const TestTempDir&) = delete;

	const std::filesystem::path& Path() const { return m_Path; }
	std::filesystem::path operator/(const std::filesystem::path& child) const { return m_Path / child; }

	// For helpers that hand out a path and have no fixture to clean up with: a folder for the running test that lives
	// until the process ends, then is removed. Every call gives a new folder.
	static std::filesystem::path Scratch(const std::string& label) {
		static std::mutex mutex;
		static std::vector<std::unique_ptr<TestTempDir>> folders;
		auto folder = std::make_unique<TestTempDir>(label);
		const auto path = folder->Path();
		std::lock_guard lock(mutex);
		folders.push_back(std::move(folder));
		return path;
	}

	// Empties the folder (keeping it) so a test can start over
	void Clear() const {
		if (m_Path.empty()) return;
		std::error_code error;
		for (const auto& entry : std::filesystem::directory_iterator(m_Path, error)) std::filesystem::remove_all(entry.path(), error);
	}

private:
	static int ProcessId() {
#ifdef _WIN32
		return _getpid();
#else
		return static_cast<int>(::getpid());
#endif
	}

	static std::string ToHex(uint64_t value) {
		static const char digits[] = "0123456789abcdef";
		std::string text;
		for (int shift = 60; shift >= 0; shift -= 4) text += digits[(value >> shift) & 0xF];
		return text;
	}

	// Parameterized test names hold '/', and nothing else outside [A-Za-z0-9_-] belongs in a folder name
	static std::string Sanitize(const std::string& text) {
		std::string out;
		for (const char c : text) {
			const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
			out += plain ? c : '_';
		}
		return out;
	}

	std::filesystem::path m_Path;
};

#endif // TESTTEMPDIR_H

// Memory and time the cached CDClient tables take (issue 622). Off by default: run with
//   DLU_CDSERVER_SQLITE=<CDServer.sqlite> ./dGameTests --gtest_also_run_disabled_tests --gtest_filter='*CDClientMemory*'
// Reports the heap bytes each table holds after loading (glibc mallinfo2) and the load time.
#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

#include "GameDependencies.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDBehaviorParameterTable.h"
#include "CDBehaviorTemplateTable.h"
#include "CDSkillBehaviorTable.h"

namespace {
	int64_t HeapInUse() {
#if defined(__GLIBC__)
		malloc_trim(0);
		return static_cast<int64_t>(mallinfo2().uordblks);
#else
		return 0;
#endif
	}

	struct Measured {
		int64_t bytes;
		double milliseconds;
	};

	Measured Measure(const std::function<void()>& load) {
		const auto before = HeapInUse();
		const auto start = std::chrono::steady_clock::now();
		load();
		const auto end = std::chrono::steady_clock::now();
		return { HeapInUse() - before, std::chrono::duration<double, std::milli>(end - start).count() };
	}
}

class CDClientMemoryBenchmark : public GameDependenciesTest {
protected:
	void SetUp() override {
		std::string path;
		if (const char* env = std::getenv("DLU_CDSERVER_SQLITE")) path = env;
		else path = std::string(PROJECT_SOURCE_DIR) + "/build/resServer/CDServer.sqlite";
		if (!std::filesystem::exists(path)) GTEST_SKIP() << "No CDServer.sqlite at " << path;
		SetUpDependencies();
		CDClientDatabase::Connect(path);
		CDClientDatabase::ExecuteDML("PRAGMA query_only = ON;");
	}
	void TearDown() override {
		if (!IsSkipped()) TearDownDependencies();
	}
};

TEST_F(CDClientMemoryBenchmark, DISABLED_TableMemory) {
	const auto report = [](const char* name, const Measured& measured) {
		std::printf("%-28s %10.2f MB %9.1f ms\n", name, static_cast<double>(measured.bytes) / (1024.0 * 1024.0), measured.milliseconds);
	};
	report("BehaviorParameter", Measure([] { CDBehaviorParameterTable::Instance().LoadValuesFromDatabase(); }));
	report("BehaviorTemplate", Measure([] { CDBehaviorTemplateTable::Instance().LoadValuesFromDatabase(); }));
	report("SkillBehavior", Measure([] { CDSkillBehaviorTable::Instance().LoadValuesFromDatabase(); }));
	CDClientManager::ResetTables();
	report("All tables", Measure([] { CDClientManager::LoadValuesFromDatabase({}); }));

	// Lookups: every parameter of every behavior, as skills read them
	const auto start = std::chrono::steady_clock::now();
	double sum = 0.0;
	for (uint32_t behavior = 0; behavior < 40000; behavior += 7) {
		sum += CDBehaviorParameterTable::Instance().GetValue(behavior, "action", 0.0f);
		sum += static_cast<double>(CDBehaviorParameterTable::Instance().GetParametersByBehaviorID(behavior).size());
	}
	const auto end = std::chrono::steady_clock::now();
	std::printf("%-28s %21.1f ms (checksum %.0f)\n", "Parameter lookups", std::chrono::duration<double, std::milli>(end - start).count(), sum);
}

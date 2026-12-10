#include <gtest/gtest.h>
#include <filesystem>
#include "Game.h"
#include "Logger.h"
#include "../TestTempDir.h"

class dConfig;

namespace Game {
	Logger* logger = nullptr;
	dConfig* config = nullptr; // code under test treats a missing config as all defaults
}

// Code under test logs through Game::logger, so give it a real logger writing to a temp file
class WebTestEnvironment : public ::testing::Environment {
public:
	void SetUp() override {
		m_Temp = std::make_unique<TestTempDir>("dWebTests");
		const auto path = *m_Temp / "dWebTests.log";
		Game::logger = new Logger(path.string(), false, false);
	}

	void TearDown() override {
		delete Game::logger;
		Game::logger = nullptr;
		m_Temp.reset();
	}

private:
	std::unique_ptr<TestTempDir> m_Temp;
};

static const auto* const g_Environment = ::testing::AddGlobalTestEnvironment(new WebTestEnvironment());

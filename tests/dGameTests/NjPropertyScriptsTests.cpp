// The server scripts the Ninjago property zones (2050-2053) name
#include "GameDependencies.h"

#include "CppScripts.h"

#include <gtest/gtest.h>

class NjPropertyScriptsTest : public GameDependenciesTest {
protected:
	void SetUp() override { SetUpDependencies(); }
	void TearDown() override { TearDownDependencies(); }
};

// The Earth property's plaque spawner names a script no client has, so it runs none, like the other three plaques
TEST_F(NjPropertyScriptsTest, EarthPlaqueScriptRunsNothing) {
	const std::string plaque = "scripts\\02_server\\Map\\General\\L_PROPERTY_PLAGUE.lua";
	EXPECT_TRUE(CppScripts::IsPorted(plaque));
	EXPECT_EQ(CppScripts::GetScript(nullptr, plaque), CppScripts::GetInvalidScript());
}

// Every one of the four maps has nine of these death planes
TEST_F(NjPropertyScriptsTest, DeathPlanesArePorted) {
	const std::string teleport = "scripts\\ai\\NS\\NS_PP_01\\L_NS_PP_01_TELEPORT.lua";
	EXPECT_TRUE(CppScripts::IsPorted(teleport));
	EXPECT_NE(CppScripts::GetScript(nullptr, teleport), CppScripts::GetInvalidScript());
}

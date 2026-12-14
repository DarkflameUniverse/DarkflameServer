// Which server script an object runs: as the client picks its script, a non-empty custom script in the level config
// always wins over the ScriptComponent row's; an empty or missing one leaves the row's.
#include "GameDependencies.h"

#include "BitStream.h"
#include "GameMessages.h"
#include "CDClientManager.h"
#include "CDScriptComponentTable.h"
#include "Entity.h"
#include "ScriptComponent.h"

#include <gtest/gtest.h>

namespace {
	const std::string cannonScript = "scripts\\ai\\MINIGAME\\SG_GF\\SERVER\\SG_CANNON.lua";
	const std::string targetScript = "scripts/ai/ACT/SG_TARGET.lua";
	const std::string emptyScript = "scripts\\empty.lua";
	const std::string playClientScript = "scripts\\client\\ai\\WILD\\L_GP_play_client.lua";
	const std::string otherClientScript = "scripts\\client\\ai\\WILD\\L_GP_cancel_client.lua";
}

class ScriptComponentTests : public GameDependenciesTest {
protected:
	std::unique_ptr<Entity> entity;

	void SetUp() override {
		SetUpDependencies();
		auto& scripts = CDClientManager::GetEntriesMutable<CDScriptComponentTable>();
		scripts[90001] = { 90001, cannonScript, "" };
		scripts[90002] = { 90002, emptyScript, "" };
		scripts[90003] = { 90003, "", "" };
		scripts[90004] = { 90004, "", playClientScript };
		scripts[90005] = { 90005, "", otherClientScript };
		entity = std::make_unique<Entity>(1, info);
	}

	void TearDown() override {
		entity.reset();
		auto& scripts = CDClientManager::GetEntriesMutable<CDScriptComponentTable>();
		scripts.erase(90001);
		scripts.erase(90002);
		scripts.erase(90003);
		scripts.erase(90004);
		scripts.erase(90005);
		TearDownDependencies();
	}

	CppScripts::Script* Load(const int32_t componentID) {
		ScriptComponent component(entity.get(), componentID);
		component.LoadDataFromTemplate();
		component.LoadConfigData();
		return component.GetScript();
	}
};

TEST(ScriptComponentChoice, CustomScriptWinsOverTheRowScript) {
	EXPECT_EQ(ScriptComponent::ChooseServerScript(cannonScript, targetScript), targetScript);
	EXPECT_EQ(ScriptComponent::ChooseServerScript(emptyScript, targetScript), targetScript);
	EXPECT_EQ(ScriptComponent::ChooseServerScript("", targetScript), targetScript);
}

TEST(ScriptComponentChoice, EmptyCustomScriptKeepsTheRowScript) {
	EXPECT_EQ(ScriptComponent::ChooseServerScript(cannonScript, ""), cannonScript);
	EXPECT_EQ(ScriptComponent::ChooseServerScript("", ""), "");
}

TEST(ScriptComponentChoice, UnportedReplacementIsReportedOncePerLot) {
	EXPECT_TRUE(ScriptComponent::FirstUnportedReplacement(999901));
	EXPECT_FALSE(ScriptComponent::FirstUnportedReplacement(999901));
	EXPECT_TRUE(ScriptComponent::FirstUnportedReplacement(999902));
}

TEST(ScriptComponentChoice, PortedScripts) {
	EXPECT_TRUE(CppScripts::IsPorted(cannonScript));
	EXPECT_TRUE(CppScripts::IsPorted(targetScript));
	EXPECT_TRUE(CppScripts::IsPorted(emptyScript)); // left out on purpose
	EXPECT_FALSE(CppScripts::IsPorted("scripts\\no\\such\\script.lua"));
}

TEST_F(ScriptComponentTests, RowScriptWithoutCustomScript) {
	EXPECT_EQ(Load(90001), CppScripts::GetScript(entity.get(), cannonScript));
}

TEST_F(ScriptComponentTests, EmptyCustomScriptKeepsTheRowScript) {
	entity->SetVar<std::string>(u"custom_script_server", "");
	EXPECT_EQ(Load(90001), CppScripts::GetScript(entity.get(), cannonScript));
}

TEST_F(ScriptComponentTests, CustomScriptWinsOverAPortedRowScript) {
	entity->SetVar<std::string>(u"custom_script_server", targetScript);
	EXPECT_EQ(Load(90001), CppScripts::GetScript(entity.get(), targetScript));
}

TEST_F(ScriptComponentTests, CustomScriptWinsOverTheEmptyScript) {
	entity->SetVar<std::string>(u"custom_script_server", targetScript);
	EXPECT_EQ(Load(90002), CppScripts::GetScript(entity.get(), targetScript));
}

TEST_F(ScriptComponentTests, CustomScriptWithoutARowScript) {
	entity->SetVar<std::string>(u"custom_script_server", targetScript);
	EXPECT_EQ(Load(90003), CppScripts::GetScript(entity.get(), targetScript));
}

// A client-only script with a server part runs it on the server; another client-only script runs none
TEST_F(ScriptComponentTests, ClientOnlyScriptWithAServerPart) {
	auto* const serverPart = CppScripts::GetClientScriptServerPart(playClientScript);
	ASSERT_NE(serverPart, nullptr);
	EXPECT_EQ(CppScripts::GetClientScriptServerPart("scripts\\client\\ai\\WILD\\L_GP_play_02_client.lua"), serverPart);
	EXPECT_EQ(Load(90004), serverPart);
	EXPECT_EQ(CppScripts::GetClientScriptServerPart(otherClientScript), nullptr);
	EXPECT_EQ(Load(90005), CppScripts::GetInvalidScript());
}

// A custom server script still wins over a client-only script's server part
TEST_F(ScriptComponentTests, CustomScriptWinsOverAServerPart) {
	entity->SetVar<std::string>(u"custom_script_server", targetScript);
	EXPECT_EQ(Load(90004), CppScripts::GetScript(entity.get(), targetScript));
}

// Not ported: the object runs no script (the row's is lost until the custom one is ported)
TEST_F(ScriptComponentTests, UnportedCustomScriptStillWins) {
	entity->SetVar<std::string>(u"custom_script_server", std::string("scripts\\no\\such\\script.lua"));
	EXPECT_EQ(Load(90001), CppScripts::GetInvalidScript());
}

namespace {
	// The construction bits of the script component of an object with a custom server script and no script row
	uint32_t ScriptConstructionBits(EntityInfo info, const LWOOBJID spawnerID, const int32_t scene) {
		info.spawnerID = spawnerID;
		info.scene = scene;
		info.settings.Insert<std::string>(u"custom_script_server", "scripts\\02_server\\Map\\AG\\L_NPC_AG_COURSE_STARTER.lua");
		Entity entity(2, info);
		ScriptComponent component(&entity, -1);
		component.LoadDataFromTemplate();
		component.LoadConfigData();
		RakNet::BitStream stream;
		component.Serialize(stream, true);
		return stream.GetNumberOfBitsUsed();
	}
}

// The client copies the config of a zone spawner into what it spawns, makes a script component for its custom script
// and reads the network settings bit (AG course starter, LOT 4967; the AG bus door and the NJ movers). Without the bit
// the rest of the construction was a bit out and the client logged "Bad FX Unserialize" or ran out of data.
TEST_F(ScriptComponentTests, ZoneSpawnerCustomScriptIsSent) {
	EXPECT_EQ(ScriptConstructionBits(info, 0x10000000000001LL, 0), 1u);
}

// A spawner made by a script or from a path has no config the client can find, and a placed object's construction
// does not carry its config: no script component on the client
TEST_F(ScriptComponentTests, CustomScriptTheClientDoesNotHaveIsNotSent) {
	EXPECT_EQ(ScriptConstructionBits(info, 0x10000000000001LL, -1), 0u);
	EXPECT_EQ(ScriptConstructionBits(info, 0, 0), 0u);
}

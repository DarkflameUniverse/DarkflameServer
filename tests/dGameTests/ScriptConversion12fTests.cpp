#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Entity.h"
#include "EntityManager.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "02_server/DLU/DLUVanityTeleportingObject.h"
#include "02_server/Equipment/BootyDigServer.h"
#include "02_server/Equipment/MaestromExtracticatorServer.h"
#include "02_server/Pets/DamagingPets.h"
#include "02_server/Pets/PetFromDigServer.h"
#include "02_server/Pets/PetFromObjectServer.h"
#include "EquipmentScripts/PersonalFortress.h"
#include "ScriptedPowerupSpawner.h"
#include "SpawnPetBaseServer.h"
#include "02_server/Map/PR/SpawnGryphonServer.h"
#include "ai/LuaAI/LuaAIScript.h"
#include "client/ai/PR/CrabServer.h"
#include "client/ai/PR/PrWhistle.h"
#include "zone/LUPs/RobotCity_Intro/WblRobotCitizen.h"
#include "zone/LUPs/WblFrogBridge.h"
#include "zone/LUPs/WblGenericZone.h"
#include "zone/LUPs/WblStarflies.h"

// The scripts 50.12f converted: each registers the messages it handles at its script component, and none is left
// on the transitional hooks
class ScriptConversion12fTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
	}
	void TearDown() override { TearDownDependencies(); }

	template<typename T, typename... Args>
	void ExpectRegistered(const std::vector<MessageType::Game>& messages, Args... args) {
		T script{ args... };
		info.lot = 0;
		Entity object(0x1000000000000040LL, info);
		auto* const component = object.AddComponent<ScriptComponent>(-1, "", false);
		component->SetScript(&script);
		EXPECT_FALSE(component->UsesLegacyHooks()) << typeid(T).name();
		for (const auto id : messages) {
			EXPECT_TRUE(component->HandlesMessage(id)) << typeid(T).name() << " " << static_cast<int>(id);
		}
	}
};

TEST_F(ScriptConversion12fTests, EveryConvertedScriptRegistersItsMessages) {
	using enum MessageType::Game;
	ExpectRegistered<DLUVanityTeleportingObject>({ TIMER_DONE });
	ExpectRegistered<BootyDigServer>({ PLAYER_LOADED, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<MaestromExtracticatorServer>({ FIRE_EVENT_SERVER_SIDE, TIMER_DONE });
	ExpectRegistered<DamagingPets>({ PLAYER_LOADED, NOTIFY_PET_TAMING_MINIGAME, SKILL_EVENT_FIRED, TIMER_DONE });
	ExpectRegistered<PetFromDigServer>({ TIMER_DONE, NOTIFY_PET_TAMING_MINIGAME });
	ExpectRegistered<PetFromObjectServer>({ TIMER_DONE, NOTIFY_PET_TAMING_MINIGAME });
	ExpectRegistered<PersonalFortress>({ DIE, TIMER_DONE });
	ExpectRegistered<ScriptedPowerupSpawner>({ TIMER_DONE });
	ExpectRegistered<LuaAIScript>({ PROXIMITY_UPDATE, ON_HIT, TIMER_DONE, DIE, NOTIFY_OBJECT, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<SpawnPetBaseServer>({ REQUEST_USE });
	ExpectRegistered<SpawnGryphonServer>({ REQUEST_USE });
	ExpectRegistered<CrabServer>({ TIMER_DONE, NOTIFY_PET_TAMING_MINIGAME });
	ExpectRegistered<PrWhistle>({ FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<WblRobotCitizen>({ REQUEST_USE, TIMER_DONE });
	ExpectRegistered<WblFrogBridge>({ PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<WblGenericZone>({ FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<WblStarflies>({ MISSION_DIALOGUE_OK });
}

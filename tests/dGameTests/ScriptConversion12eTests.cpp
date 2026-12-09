#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Entity.h"
#include "EntityManager.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "02_server/Enemy/AG/BossSpiderQueenEnemyServer.h"
#include "02_server/Enemy/AM/AmDarklingDragon.h"
#include "02_server/Enemy/AM/AmSkeletonEngineer.h"
#include "02_server/Enemy/FV/FvMaelstromCavalry.h"
#include "02_server/Enemy/FV/FvMaelstromDragon.h"
#include "02_server/Enemy/General/BaseEnemyMech.h"
#include "02_server/Enemy/General/CountdownDestroyAI.h"
#include "02_server/Enemy/General/GfApeSmashingQB.h"
#include "02_server/Enemy/General/TreasureChestDragonServer.h"
#include "02_server/Enemy/Waves/WaveBossHammerling.h"
#include "02_server/Enemy/Waves/WaveBossHorsemen.h"
#include "02_server/Enemy/Waves/WaveBossSpiderling.h"
#include "02_server/Objects/AgSurvivalBuffStation.h"
#include "02_server/Objects/Hatchlings/HatchlingPets.h"
#include "02_server/Objects/NjSpinnerServer.h"
#include "02_server/Objects/StinkyFishTarget.h"
#include "ai/ACT/ActMine.h"
#include "ai/ACT/ActPlayerDeathTrigger.h"
#include "ai/ACT/ActVehicleDeathTrigger.h"
#include "ai/ACT/FootRace/BaseFootRaceManager.h"

// The scripts 50.12e converted (Enemy, Objects, ai/*): each registers the messages it handles at its script component.
// Scripts whose base class is not converted yet keep the transitional hooks of that base, so only the messages are checked
class ScriptConversion12eTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
	}
	void TearDown() override { TearDownDependencies(); }

	template<typename T>
	void ExpectRegistered(const std::vector<MessageType::Game>& messages, const bool legacyBase = false) {
		T script;
		info.lot = 0;
		Entity object(0x1000000000000040LL, info);
		auto* const component = object.AddComponent<ScriptComponent>(-1, "", false);
		component->SetScript(&script);
		if (!legacyBase) EXPECT_FALSE(component->UsesLegacyHooks()) << typeid(T).name();
		for (const auto id : messages) {
			EXPECT_TRUE(component->HandlesMessage(id)) << typeid(T).name() << " " << static_cast<int>(id);
		}
	}
};

TEST_F(ScriptConversion12eTests, EveryConvertedScriptRegistersItsMessages) {
	using enum MessageType::Game;
	ExpectRegistered<BossSpiderQueenEnemyServer>({ PROXIMITY_UPDATE, FIRE_EVENT_SERVER_SIDE, NOTIFY_OBJECT, DIE, CAST_SKILL, TIMER_DONE, HIT_OR_HEAL_RESULT });
	ExpectRegistered<AmDarklingDragon>({ DIE, HIT_OR_HEAL_RESULT, TIMER_DONE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<AmSkeletonEngineer>({ ON_HIT }, true);
	ExpectRegistered<FvMaelstromCavalry>({ DIE });
	ExpectRegistered<FvMaelstromDragon>({ DIE, HIT_OR_HEAL_RESULT, TIMER_DONE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<BaseEnemyMech>({ DIE });
	ExpectRegistered<CountdownDestroyAI>({ ON_HIT, TIMER_DONE });
	ExpectRegistered<GfApeSmashingQB>({ TIMER_DONE });
	ExpectRegistered<TreasureChestDragonServer>({ REQUEST_USE });
	ExpectRegistered<WaveBossHammerling>({ FIRE_EVENT_SERVER_SIDE }, true);
	ExpectRegistered<WaveBossHorsemen>({ FIRE_EVENT_SERVER_SIDE }, true);
	ExpectRegistered<WaveBossSpiderling>({ FIRE_EVENT_SERVER_SIDE }, true);
	ExpectRegistered<AgSurvivalBuffStation>({ TIMER_DONE });
	ExpectRegistered<HatchlingPets>({ PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<NjSpinnerServer>({ REQUEST_USE, FIRE_EVENT_SERVER_SIDE, PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<StinkyFishTarget>({ SKILL_EVENT_FIRED, TIMER_DONE });
	ExpectRegistered<ActMine>({ REBUILD_NOTIFY_STATE, PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<ActPlayerDeathTrigger>({ COLLISION_PHANTOM });
	ExpectRegistered<ActVehicleDeathTrigger>({ COLLISION_PHANTOM });
	ExpectRegistered<BaseFootRaceManager>({ FIRE_EVENT_SERVER_SIDE }, true);
}

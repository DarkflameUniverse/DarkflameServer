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
#include "ai/AG/ActSharkPlayerDeathTrigger.h"
#include "ai/AG/AgBusDoor.h"
#include "ai/AG/AgFans.h"
#include "ai/AG/AgImagSmashable.h"
#include "ai/AG/AgJetEffectServer.h"
#include "ai/AG/AgPicnicBlanket.h"
#include "ai/AG/AgQbElevator.h"
#include "ai/AG/AgShipPlayerDeathTrigger.h"
#include "ai/AG/AgShipPlayerShockServer.h"
#include "ai/AG/AgShipShake.h"
#include "ai/AG/AgSpaceStuff.h"
#include "ai/AG/AgSpiderBossMessage.h"
#include "ai/AG/AgTurret.h"

// The scripts 50.12e converted (Enemy, Objects, ai/*): each registers the messages it handles at its script component.
// Scripts whose base class is not converted yet keep the transitional hooks of that base, so only the messages are checked
class ScriptConversion12eTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
	}
	void TearDown() override { TearDownDependencies(); }

	template<typename T, typename... Args>
	void ExpectRegistered(const std::vector<MessageType::Game>& messages, const bool legacyBase = false, Args... args) {
		T script{ args... };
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
	ExpectRegistered<ActSharkPlayerDeathTrigger>({ FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<AgBusDoor>({ PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<AgFans>({ FIRE_EVENT_SERVER_SIDE, DIE });
	ExpectRegistered<AgImagSmashable>({ DIE });
	ExpectRegistered<AgJetEffectServer>({ REQUEST_USE, TIMER_DONE });
	ExpectRegistered<AgPicnicBlanket>({ REQUEST_USE });
	ExpectRegistered<AgQbElevator>({ PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<AgShipPlayerDeathTrigger>({ COLLISION_PHANTOM });
	ExpectRegistered<AgShipPlayerShockServer>({ REQUEST_USE, TIMER_DONE });
	ExpectRegistered<AgShipShake>({ TIMER_DONE });
	ExpectRegistered<AgSpaceStuff>({ TIMER_DONE });
	ExpectRegistered<AgSpiderBossMessage>({ COLLISION_PHANTOM, OFF_COLLISION_PHANTOM, TIMER_DONE });
	ExpectRegistered<AgTurret>({ REBUILD_NOTIFY_STATE, REBUILD_START }, true, false);
}

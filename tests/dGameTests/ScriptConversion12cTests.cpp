#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Entity.h"
#include "EntityManager.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"

#include "02_server/Map/AG/AgBugsprayer.h"
#include "02_server/Map/AG/AgCagedBricksServer.h"
#include "02_server/Map/AG/AgLaserSensorServer.h"
#include "02_server/Map/AG/AgMonumentBirds.h"
#include "02_server/Map/AG/AgMonumentLaserServer.h"
#include "02_server/Map/AG/AgMonumentRaceCancel.h"
#include "02_server/Map/AG/AgMonumentRaceGoal.h"
#include "02_server/Map/AG/NpcAgCourseStarter.h"
#include "02_server/Map/AG/NpcCowboyServer.h"
#include "02_server/Map/AG/NpcEpsilonServer.h"
#include "02_server/Map/AG/NpcNjAssistantServer.h"
#include "02_server/Map/AG/NpcPirateServer.h"
#include "02_server/Map/AG/NpcWispServer.h"
#include "02_server/Map/AG/RemoveRentalGear.h"
#include "02_server/Map/AM/AmBlueX.h"
#include "02_server/Map/AM/AmBridge.h"
#include "02_server/Map/AM/AmConsoleTeleportServer.h"
#include "02_server/Map/AM/AmDrawBridge.h"
#include "02_server/Map/AM/AmDropshipComputer.h"
#include "02_server/Map/AM/AmShieldGenerator.h"
#include "02_server/Map/AM/AmShieldGeneratorQuickbuild.h"
#include "02_server/Map/AM/AmSkeletonSpawnerVolume.h"
#include "02_server/Map/AM/AmSkullkinDrill.h"
#include "02_server/Map/AM/AmSkullkinDrillStand.h"
#include "02_server/Map/AM/AmSkullkinTower.h"
#include "02_server/Map/AM/AmTeapotServer.h"
#include "02_server/Map/AM/RandomSpawnerFin.h"
#include "02_server/Map/AM/RandomSpawnerPit.h"
#include "02_server/Map/AM/RandomSpawnerStr.h"
#include "02_server/Map/AM/RandomSpawnerZip.h"
#include "02_server/Map/AM/WanderingVendor.h"
#include "02_server/Map/FV/EnemyRoninSpawner.h"
#include "02_server/Map/FV/FvCandle.h"
#include "02_server/Map/FV/FvHorsemenTrigger.h"
#include "02_server/Map/FV/ImgBrickConsoleQB.h"
#include "02_server/Map/FV/Racing/RaceFireballs.h"
#include "02_server/Map/FV/Racing/RaceMaelstromGeiser.h"
#include "02_server/Map/FV/Racing/RaceShipLapColumnsServer.h"
#include "02_server/Map/GF/GfCaptainsCannon.h"
#include "02_server/Map/GF/GfTikiTorch.h"
#include "02_server/Map/GF/MastTeleport.h"
#include "02_server/Map/General/BankInteractServer.h"
#include "02_server/Map/General/Binoculars.h"
#include "02_server/Map/General/BossGarmadonTornado.h"
#include "02_server/Map/General/BossManagerServer.h"
#include "02_server/Map/General/ElementalChestsServer.h"
#include "02_server/Map/General/EnemyClearThreat.h"
#include "02_server/Map/General/EventCounterUtil.h"
#include "02_server/Map/General/ExplodingAsset.h"
#include "02_server/Map/General/ImaginationBackpackHealServer.h"
#include "02_server/Map/General/KillCounterUtil.h"
#include "02_server/Map/General/MailBoxServer.h"
#include "02_server/Map/General/Ninjago/NjIceRailActivator.h"
#include "02_server/Map/General/Ninjago/NjRailActivatorsServer.h"
#include "02_server/Map/General/Ninjago/NjRailPostServer.h"
#include "02_server/Map/General/Ninjago/NjhubLavaPlayerDeathTrigger.h"
#include "02_server/Map/General/NjRailSwitch.h"
#include "02_server/Map/General/PetDigServer.h"
#include "02_server/Map/General/PropertyPlatform.h"
#include "02_server/Map/General/QbEnemyStunner.h"
#include "02_server/Map/General/QbSpawner.h"
#include "02_server/Map/General/SimpleMoverSwitch.h"
#include "02_server/Map/General/SimpleOnceOnlyMoverSpinnerEvent.h"
#include "02_server/Map/General/SpinnersVol.h"
#include "02_server/Map/General/StoryBoxInteractServer.h"
#include "02_server/Map/General/TokenConsoleServer.h"
#include "02_server/Map/General/PoiMission.h"
#include "02_server/Map/General/TouchMissionUpdateServer.h"
#include "02_server/Map/General/VisToggleNotifierServer.h"
#include "02_server/Map/General/WavesManagerServer.h"
#include "02_server/Map/General/WishingWellServer.h"

// The scripts 50.12c converted (Map: AG, AM, FV, GF, General): each registers the messages it handles at its script
// component, and none keeps the transitional virtual hooks
class ScriptConversion12cTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
	}
	void TearDown() override { TearDownDependencies(); }

	template<typename T>
	void ExpectRegistered(const std::vector<MessageType::Game>& messages) {
		T script;
		info.lot = 0;
		Entity object(0x1000000000000040LL, info);
		auto* const component = object.AddComponent<ScriptComponent>(-1, "", false);
		component->SetScript(&script);
		for (const auto id : messages) {
			EXPECT_TRUE(component->HandlesMessage(id)) << typeid(T).name() << " " << static_cast<int>(id);
		}
	}
};

TEST_F(ScriptConversion12cTests, EveryConvertedScriptRegistersItsMessages) {
	using enum MessageType::Game;
	ExpectRegistered<AgBugsprayer>({ TIMER_DONE });
	ExpectRegistered<AgCagedBricksServer>({ REQUEST_USE });
	ExpectRegistered<AgLaserSensorServer>({ COLLISION_PHANTOM });
	ExpectRegistered<AgMonumentBirds>({ PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<AgMonumentLaserServer>({ DIE });
	ExpectRegistered<AgMonumentRaceCancel>({ COLLISION_PHANTOM });
	ExpectRegistered<AgMonumentRaceGoal>({ PROXIMITY_UPDATE });
	ExpectRegistered<NpcAgCourseStarter>({ REQUEST_USE, MESSAGE_BOX_RESPOND, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<NpcCowboyServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<NpcEpsilonServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<NpcNjAssistantServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<NpcPirateServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<NpcWispServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<RemoveRentalGear>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<AmBlueX>({ REQUEST_USE, SKILL_EVENT_FIRED });
	ExpectRegistered<AmBridge>({ TIMER_DONE });
	ExpectRegistered<AmConsoleTeleportServer>({ REQUEST_USE, MESSAGE_BOX_RESPOND, CHOICE_BOX_RESPOND, TIMER_DONE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<AmDrawBridge>({ REQUEST_USE, TIMER_DONE, NOTIFY_OBJECT });
	ExpectRegistered<AmDropshipComputer>({ REQUEST_USE, DIE, TIMER_DONE });
	ExpectRegistered<AmShieldGenerator>({ PROXIMITY_UPDATE, DIE, TIMER_DONE });
	ExpectRegistered<AmShieldGeneratorQuickbuild>({ PROXIMITY_UPDATE, DIE, TIMER_DONE });
	ExpectRegistered<AmSkeletonSpawnerVolume>({ COLLISION_PHANTOM, OFF_COLLISION_PHANTOM, TIMER_DONE });
	ExpectRegistered<AmSkullkinDrill>({ SKILL_EVENT_FIRED, REQUEST_USE, HIT_OR_HEAL_RESULT, TIMER_DONE });
	ExpectRegistered<AmSkullkinDrillStand>({ NOTIFY_OBJECT, PROXIMITY_UPDATE });
	ExpectRegistered<AmSkullkinTower>({ CHILD_LOADED, PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<AmTeapotServer>({ REQUEST_USE });
	ExpectRegistered<RandomSpawnerFin>({ TIMER_DONE });
	ExpectRegistered<RandomSpawnerPit>({ TIMER_DONE });
	ExpectRegistered<RandomSpawnerStr>({ TIMER_DONE });
	ExpectRegistered<RandomSpawnerZip>({ TIMER_DONE });
	ExpectRegistered<WanderingVendor>({ PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<EnemyRoninSpawner>({ TIMER_DONE, PROXIMITY_UPDATE, ON_HIT });
	ExpectRegistered<FvCandle>({ ON_HIT, SKILL_EVENT_FIRED, TIMER_DONE });
	ExpectRegistered<FvHorsemenTrigger>({ PROXIMITY_UPDATE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<ImgBrickConsoleQB>({ REQUEST_USE, DIE, TIMER_DONE });
	ExpectRegistered<RaceFireballs>({ TIMER_DONE });
	ExpectRegistered<RaceMaelstromGeiser>({ PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<RaceShipLapColumnsServer>({ COLLISION_PHANTOM });
	ExpectRegistered<GfCaptainsCannon>({ REQUEST_USE, TIMER_DONE });
	ExpectRegistered<GfTikiTorch>({ REQUEST_USE, TIMER_DONE, SKILL_EVENT_FIRED });
	ExpectRegistered<MastTeleport>({ TIMER_DONE });
	ExpectRegistered<BankInteractServer>({ REQUEST_USE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<Binoculars>({ REQUEST_USE });
	ExpectRegistered<BossGarmadonTornado>({ NOTIFY_OBJECT, PLATFORM_AT_LAST_WAYPOINT, PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<BossManagerServer>({ COLLISION_PHANTOM, NOTIFY_OBJECT, TIMER_DONE });
	ExpectRegistered<ElementalChestsServer>({ REQUEST_USE });
	ExpectRegistered<EnemyClearThreat>({ COLLISION_PHANTOM });
	ExpectRegistered<EventCounterUtil>({ FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<ExplodingAsset>({ ON_HIT, PROXIMITY_UPDATE });
	ExpectRegistered<ImaginationBackpackHealServer>({ SKILL_EVENT_FIRED });
	ExpectRegistered<KillCounterUtil>({ FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<MailBoxServer>({ REQUEST_USE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<NjIceRailActivator>({ PLAYER_RAIL_ARRIVED_NOTIFICATION });
	ExpectRegistered<NjRailActivatorsServer>({ REQUEST_USE });
	ExpectRegistered<NjRailPostServer>({ NOTIFY_OBJECT, REBUILD_NOTIFY_STATE });
	ExpectRegistered<NjhubLavaPlayerDeathTrigger>({ COLLISION_PHANTOM });
	ExpectRegistered<NjRailSwitch>({ REQUEST_USE });
	ExpectRegistered<PetDigServer>({ DIE });
	ExpectRegistered<PoiMission>({ COLLISION_PHANTOM });
	ExpectRegistered<PropertyPlatform>({ REQUEST_USE });
	ExpectRegistered<QbEnemyStunner>({ TIMER_DONE });
	ExpectRegistered<QbSpawner>({ FIRE_EVENT_SERVER_SIDE, TIMER_DONE, CHILD_LOADED });
	ExpectRegistered<SimpleMoverSwitch>({ TIMER_DONE });
	ExpectRegistered<SimpleOnceOnlyMoverSpinnerEvent>({ FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<BSpinnersVol>({ TIMER_DONE });
	ExpectRegistered<StoryBoxInteractServer>({ REQUEST_USE });
	ExpectRegistered<TokenConsoleServer>({ REQUEST_USE });
	ExpectRegistered<TouchMissionUpdateServer>({ COLLISION_PHANTOM, PROXIMITY_UPDATE });
	ExpectRegistered<VisToggleNotifierServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<WavesManagerServer>({ COLLISION_PHANTOM, TIMER_DONE });
	ExpectRegistered<WishingWellServer>({ REQUEST_USE, TIMER_DONE });
}

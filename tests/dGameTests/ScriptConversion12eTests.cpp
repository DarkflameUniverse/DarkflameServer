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
#include "ai/FV/ActNinjaSensei.h"
#include "ai/FV/ActNinjaTurret.h"
#include "ai/FV/ActParadoxPipeFix.h"
#include "ai/FV/Dragon_Instance/FvDragonInstanceServer.h"
#include "ai/FV/FvBounceOverWall.h"
#include "ai/FV/FvBrickPuzzleServer.h"
#include "ai/FV/FvConsoleLeftQuickbuild.h"
#include "ai/FV/FvConsoleRightQuickbuild.h"
#include "ai/FV/FvDragonSmashingGolemQb.h"
#include "ai/FV/FvFacilityBrick.h"
#include "ai/FV/FvFacilityPipes.h"
#include "ai/FV/FvFlyingCreviceDragon.h"
#include "ai/FV/FvFreeGfNinjas.h"
#include "ai/FV/FvGuildCreate.h"
#include "ai/FV/FvMaelstromGeyser.h"
#include "ai/FV/FvNinjaGuard.h"
#include "ai/FV/FvPandaServer.h"
#include "ai/FV/FvPandaSpawnerServer.h"
#include "ai/FV/FvPassThroughWall.h"
#include "ai/FV/TriggerGas.h"

#include "ai/GENERAL/ForceFieldEffect.h"
#include "ai/GENERAL/InstanceExitTransferPlayerToLastNonInstance.h"
#include "ai/GENERAL/LegoDieRoll.h"
#include "ai/GF/GfBanana.h"
#include "ai/GF/GfCampfire.h"
#include "ai/GF/GfJailWalls.h"
#include "ai/GF/GfJailkeepMission.h"
#include "ai/GF/GfMaelstromGeyser.h"
#include "ai/GF/GfOrgan.h"
#include "ai/GF/GfParrotCrash.h"
#include "ai/GF/PetDigBuild.h"
#include "ai/GF/PirateRep.h"
#include "ai/MINIGAME/ShootingGallery/SgTarget.h"
#include "ai/MINIGAME/SG_GF/SERVER/SGCannon.h"
#include "ai/NP/NpcNpJetpackGuy.h"
#include "ai/NP/NpcNpSpacemanBob.h"
#include "ai/NS/NS_PP_01/PropertyDeathPlane.h"
#include "ai/NS/NsConcertInstrument.h"
#include "ai/NS/NsConcertQuickBuild.h"
#include "ai/NS/NsJohnnyMissionServer.h"
#include "ai/NS/NsQbImaginationStatue.h"
#include "ai/NS/WH/RockHydrantBroken.h"
#include "ai/NS/WhFans.h"
#include "ai/PETS/HydrantSmashable.h"
#include "ai/PROPERTY/AG/AgPropGuard.h"
#include "ai/PROPERTY/AgPropguards.h"
#include "ai/PROPERTY/PropertyFXDamage.h"
#include "ai/RACING/OBJECTS/FvRaceDragon.h"
#include "ai/RACING/OBJECTS/FvRacePillarABCServer.h"
#include "ai/RACING/OBJECTS/FvRacePillarDServer.h"
#include "ai/RACING/OBJECTS/FvRaceSmashEggImagineServer.h"
#include "ai/RACING/OBJECTS/RaceImagineCrateServer.h"
#include "ai/RACING/OBJECTS/RaceImaginePowerup.h"
#include "ai/RACING/OBJECTS/RaceSmashServer.h"
#include "ai/RACING/OBJECTS/VehicleDeathTriggerWaterServer.h"
#include "ai/RACING/RaceImaginationServer.h"
#include "ai/SPEC/SpecialCoinSpawner.h"
#include "ai/SPEC/SpecialPowerupSpawner.h"
#include "ai/SPEC/SpecialSpeedBuffSpawner.h"
#include "ai/WILD/AllCrateChicken.h"
#include "ai/WILD/LupGenericInteract.h"
#include "ai/WILD/WildAmbientCrab.h"
#include "ai/WILD/WildAmbients.h"
#include "ai/WILD/WildAndScared.h"
#include "ai/WILD/WildGfGlowbug.h"
#include "ai/WILD/WildMedusa.h"
#include "ai/WILD/WildNinjaBricks.h"
#include "ai/WILD/WildNinjaSensei.h"
#include "ai/WILD/WildNinjaStudent.h"
#include "ai/WILD/WildPants.h"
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
	ExpectRegistered<ActNinjaSensei>({ TIMER_DONE });
	ExpectRegistered<ActNinjaTurret>({ REBUILD_NOTIFY_STATE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<ActParadoxPipeFix>({ REBUILD_NOTIFY_STATE });
	ExpectRegistered<FvDragonInstanceServer>({ PLAYER_LOADED });
	ExpectRegistered<FvBounceOverWall>({ COLLISION_PHANTOM });
	ExpectRegistered<FvBrickPuzzleServer>({ DIE, TIMER_DONE });
	ExpectRegistered<FvConsoleLeftQuickbuild>({ REBUILD_NOTIFY_STATE, REQUEST_USE });
	ExpectRegistered<FvConsoleRightQuickbuild>({ REBUILD_NOTIFY_STATE, REQUEST_USE });
	ExpectRegistered<FvDragonSmashingGolemQb>({ TIMER_DONE, REBUILD_NOTIFY_STATE });
	ExpectRegistered<FvFacilityBrick>({ NOTIFY_OBJECT, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<FvFacilityPipes>({ FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<FvFlyingCreviceDragon>({ TIMER_DONE });
	ExpectRegistered<FvFreeGfNinjas>({ MISSION_DIALOGUE_OK, REQUEST_USE });
	ExpectRegistered<FvGuildCreate>({ REQUEST_USE });
	ExpectRegistered<FvMaelstromGeyser>({ TIMER_DONE });
	ExpectRegistered<FvNinjaGuard>({ EMOTE_RECEIVED });
	ExpectRegistered<FvPandaServer>({ NOTIFY_PET_TAMING_MINIGAME, TIMER_DONE });
	ExpectRegistered<FvPandaSpawnerServer>({ COLLISION_PHANTOM });
	ExpectRegistered<FvPassThroughWall>({ COLLISION_PHANTOM });
	ExpectRegistered<TriggerGas>({ COLLISION_PHANTOM, OFF_COLLISION_PHANTOM, TIMER_DONE });
}

// Part 2: ai/GENERAL, GF, MINIGAME, NP, NS, PETS, PROPERTY, RACING, SPEC, WILD. SGCannon (ActivityManager) and WildMedusa, WildSnake, LupGenericInteract (LuaAIScript)
// stand on a base that is not converted yet
TEST_F(ScriptConversion12eTests, EveryConvertedAiGeneralScriptRegistersItsMessages) {
	using enum MessageType::Game;
	ExpectRegistered<ForceFieldEffect>({ COLLISION_PHANTOM });
	ExpectRegistered<InstanceExitTransferPlayerToLastNonInstance>({ REQUEST_USE, MESSAGE_BOX_RESPOND });
	ExpectRegistered<LegoDieRoll>({ TIMER_DONE });
	ExpectRegistered<GfBanana>({ ON_HIT, TIMER_DONE });
	ExpectRegistered<GfCampfire>({ FIRE_EVENT_SERVER_SIDE, SKILL_EVENT_FIRED, PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<GfJailWalls>({ REBUILD_NOTIFY_STATE });
	ExpectRegistered<GfJailkeepMission>({ REQUEST_USE, MISSION_DIALOGUE_OK });
	ExpectRegistered<GfMaelstromGeyser>({ TIMER_DONE });
	ExpectRegistered<GfOrgan>({ REQUEST_USE, TIMER_DONE });
	ExpectRegistered<GfParrotCrash>({ FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<PetDigBuild>({ DIE });
	ExpectRegistered<PirateRep>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<SgTarget>({ TIMER_DONE });
	ExpectRegistered<SGCannon>({ SHOOTING_GALLERY_FIRE, ACTIVITY_NOTIFY, REQUEST_ACTIVITY_EXIT, NOTIFY_OBJECT }, true);
	ExpectRegistered<NpcNpJetpackGuy>({ REQUEST_USE });
	ExpectRegistered<NpcNpSpacemanBob>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<PropertyDeathPlane>({ COLLISION_PHANTOM });
	ExpectRegistered<NsConcertInstrument>({ REBUILD_NOTIFY_STATE, FIRE_EVENT_SERVER_SIDE, TIMER_DONE });
	ExpectRegistered<NsConcertQuickBuild>({ DIE });
	ExpectRegistered<NsJohnnyMissionServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<NsQbImaginationStatue>({ TIMER_DONE });
	ExpectRegistered<RockHydrantBroken>({ TIMER_DONE });
	ExpectRegistered<WhFans>({ DIE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<HydrantSmashable>({ DIE });
	ExpectRegistered<AgPropGuard>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<AgPropguards>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<PropertyFXDamage>({ COLLISION_PHANTOM });
	ExpectRegistered<FvRaceDragon>({ COLLISION_PHANTOM }, false, "lap_01", 2);
	ExpectRegistered<FvRacePillarABCServer>({ COLLISION_PHANTOM, TIMER_DONE });
	ExpectRegistered<FvRacePillarDServer>({ COLLISION_PHANTOM });
	ExpectRegistered<FvRaceSmashEggImagineServer>({ DIE });
	ExpectRegistered<RaceImagineCrateServer>({ DIE });
	ExpectRegistered<RaceImaginePowerup>({ FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<RaceSmashServer>({ DIE });
	ExpectRegistered<VehicleDeathTriggerWaterServer>({ COLLISION_PHANTOM });
	ExpectRegistered<RaceImaginationServer>({ ZONE_LOADED_INFO });
	ExpectRegistered<SpecialCoinSpawner>({ PROXIMITY_UPDATE }, false, uint32_t{ 1 });
	ExpectRegistered<SpecialPowerupSpawner>({ PROXIMITY_UPDATE }, false, uint32_t{ 1 });
	ExpectRegistered<SpecialSpeedBuffSpawner>({ PROXIMITY_UPDATE });
	ExpectRegistered<AllCrateChicken>({ TIMER_DONE });
	ExpectRegistered<LupGenericInteract>({ REQUEST_USE }, true);
	ExpectRegistered<WildAmbientCrab>({ TIMER_DONE, REQUEST_USE });
	ExpectRegistered<WildAmbients>({ REQUEST_USE });
	ExpectRegistered<WildAndScared>({ REQUEST_USE });
	ExpectRegistered<WildGfGlowbug>({ FIRE_EVENT_SERVER_SIDE, REQUEST_USE });
	ExpectRegistered<WildMedusa>({ NOTIFY_OBJECT }, true);
	ExpectRegistered<WildSnake>({ NOTIFY_OBJECT }, true);
	ExpectRegistered<WildNinjaBricks>({ NOTIFY_OBJECT });
	ExpectRegistered<WildNinjaSensei>({ TIMER_DONE });
	ExpectRegistered<WildNinjaStudent>({ NOTIFY_OBJECT });
	ExpectRegistered<WildPants>({ PROXIMITY_UPDATE });
}

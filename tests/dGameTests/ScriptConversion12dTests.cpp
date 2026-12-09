#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Entity.h"
#include "EntityManager.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "02_server/Map/AM/AmTemplateSkillVolume.h"
#include "02_server/Map/General/BaseInteractDropLootServer.h"
#include "02_server/Map/NS/NsLegoClubDoor.h"
#include "02_server/Map/NS/NsLupTeleport.h"
#include "02_server/Map/NS/NsTokenConsoleServer.h"
#include "02_server/Map/NT/NtAssemblyTubeServer.h"
#include "02_server/Map/NT/NtBeamImaginationCollectors.h"
#include "02_server/Map/NT/NtCombatChallengeDummy.h"
#include "02_server/Map/NT/NtCombatChallengeExplodingDummy.h"
#include "02_server/Map/NT/NtCombatChallengeServer.h"
#include "02_server/Map/NT/NtDarkitectRevealServer.h"
#include "02_server/Map/NT/NtDirtCloudServer.h"
#include "02_server/Map/NT/NtImagBeamBuffer.h"
#include "02_server/Map/NT/NtNaomiBreadcrumbServer.h"
#include "02_server/Map/NT/NtParadoxPanelServer.h"
#include "02_server/Map/NT/NtParadoxTeleServer.h"
#include "02_server/Map/NT/NtSentinelWalkwayServer.h"
#include "02_server/Map/NT/NtSleepingGuard.h"
#include "02_server/Map/NT/NtVandaServer.h"
#include "02_server/Map/NT/NtVentureCannonServer.h"
#include "02_server/Map/NT/NtVentureSpeedPadServer.h"
#include "02_server/Map/NT/NtXRayServer.h"
#include "02_server/Map/PR/HydrantBroken.h"
#include "02_server/Map/PR/PrSeagullFly.h"
#include "02_server/Map/PR/SpawnGryphonServer.h"
#include "02_server/Map/Property/AG_Small/EnemySpiderSpawner.h"
#include "02_server/Map/Property/PropertyBankInteract.h"
#include "02_server/Map/VE/VeBricksampleServer.h"
#include "02_server/Map/VE/VeEpsilonServer.h"
#include "02_server/Map/VE/VeMissionConsole.h"
#include "02_server/Map/njhub/BurningTile.h"
#include "02_server/Map/njhub/CatapultBaseServer.h"
#include "02_server/Map/njhub/CavePrisonCage.h"
#include "02_server/Map/njhub/EarthTransPillars.h"
#include "02_server/Map/njhub/EnemySkeletonSpawner.h"
#include "02_server/Map/njhub/FallingTile.h"
#include "02_server/Map/njhub/FlameJetServer.h"
#include "02_server/Map/njhub/ImaginationShrineServer.h"
#include "02_server/Map/njhub/Lieutenant.h"
#include "02_server/Map/njhub/LightningOrbServer.h"
#include "02_server/Map/njhub/MonCoreNookDoors.h"
#include "02_server/Map/njhub/MonCoreSmashableDoors.h"
#include "02_server/Map/njhub/NjColeNPC.h"
#include "02_server/Map/njhub/NjDragonEmblemChestServer.h"
#include "02_server/Map/njhub/NjGarmadonCelebration.h"
#include "02_server/Map/njhub/NjScrollChestServer.h"
#include "02_server/Map/njhub/NjWuNPC.h"
#include "02_server/Map/njhub/OldManNPC.h"
#include "02_server/Map/njhub/RainOfArrows.h"
#include "02_server/Map/njhub/boss_instance/NjMonastryBossInstance.h"

// The scripts 50.12d converted (Map: NS, NT, PR, Property, VE, njhub, plus the AM and General bases they use): each
// registers the messages it handles at its script component. Scripts whose base class is not converted yet
// (NtVandaServer, SpawnGryphonServer, NjColeNPC, NjMonastryBossInstance) keep the transitional hooks of that base, so only the messages are checked
class ScriptConversion12dTests : public GameDependenciesTest {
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

TEST_F(ScriptConversion12dTests, EveryConvertedScriptRegistersItsMessages) {
	using enum MessageType::Game;
	ExpectRegistered<NsLegoClubDoor>({ REQUEST_USE, MESSAGE_BOX_RESPOND, CHOICE_BOX_RESPOND, TIMER_DONE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<NsLupTeleport>({ REQUEST_USE, MESSAGE_BOX_RESPOND, CHOICE_BOX_RESPOND, TIMER_DONE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<NsTokenConsoleServer>({ REQUEST_USE });
	ExpectRegistered<NtAssemblyTubeServer>({ PLAYER_LOADED, PROXIMITY_UPDATE });
	ExpectRegistered<NtBeamImaginationCollectors>({ TIMER_DONE });
	ExpectRegistered<NtCombatChallengeDummy>({ DIE, HIT_OR_HEAL_RESULT });
	ExpectRegistered<NtCombatChallengeExplodingDummy>({ DIE, HIT_OR_HEAL_RESULT });
	ExpectRegistered<NtCombatChallengeServer>({ REQUEST_USE, DIE, HIT_OR_HEAL_RESULT, FIRE_EVENT_SERVER_SIDE, MESSAGE_BOX_RESPOND, CHILD_LOADED, TIMER_DONE });
	ExpectRegistered<NtDarkitectRevealServer>({ REQUEST_USE });
	ExpectRegistered<NtDirtCloudServer>({ SKILL_EVENT_FIRED });
	ExpectRegistered<NtImagBeamBuffer>({ PROXIMITY_UPDATE, TIMER_DONE });
	ExpectRegistered<NtNaomiBreadcrumbServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<NtParadoxPanelServer>({ REQUEST_USE });
	ExpectRegistered<NtParadoxTeleServer>({ PLAYER_LOADED, PROXIMITY_UPDATE });
	ExpectRegistered<NtSentinelWalkwayServer>({ PROXIMITY_UPDATE });
	ExpectRegistered<NtSleepingGuard>({ EMOTE_RECEIVED, TIMER_DONE });
	ExpectRegistered<NtVandaServer>({ MISSION_DIALOGUE_OK }, true);
	ExpectRegistered<NtVentureCannonServer>({ REQUEST_USE });
	ExpectRegistered<NtVentureSpeedPadServer>({ PROXIMITY_UPDATE });
	ExpectRegistered<NtXRayServer>({ COLLISION_PHANTOM });
	ExpectRegistered<HydrantBroken>({ TIMER_DONE });
	ExpectRegistered<PrSeagullFly>({ PROXIMITY_UPDATE });
	ExpectRegistered<SpawnGryphonServer>({ REQUEST_USE }, true);
	ExpectRegistered<EnemySpiderSpawner>({ FIRE_EVENT_SERVER_SIDE, TIMER_DONE });
	ExpectRegistered<PropertyBankInteract>({ PLAYER_LOADED, REQUEST_USE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<VeBricksampleServer>({ REQUEST_USE });
	ExpectRegistered<VeEpsilonServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<VeMissionConsole>({ REQUEST_USE });
	ExpectRegistered<AmTemplateSkillVolume>({ SKILL_EVENT_FIRED });
	ExpectRegistered<BaseInteractDropLootServer>({ REQUEST_USE });
	ExpectRegistered<BurningTile>({ FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<CatapultBaseServer>({ NOTIFY_OBJECT, TIMER_DONE });
	ExpectRegistered<CavePrisonCage>({ REBUILD_NOTIFY_STATE, TIMER_DONE });
	ExpectRegistered<EarthTransPillars>({ FIRE_EVENT_SERVER_SIDE, TIMER_DONE });
	ExpectRegistered<EnemySkeletonSpawner>({ TIMER_DONE, PROXIMITY_UPDATE, ON_HIT });
	ExpectRegistered<FallingTile>({ COLLISION_PHANTOM, TIMER_DONE });
	ExpectRegistered<FlameJetServer>({ COLLISION_PHANTOM, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<ImaginationShrineServer>({ REQUEST_USE });
	ExpectRegistered<Lieutenant>({ DIE });
	ExpectRegistered<LightningOrbServer>({ COLLISION_PHANTOM });
	ExpectRegistered<MonCoreNookDoors>({ FIRE_EVENT_SERVER_SIDE, TIMER_DONE });
	ExpectRegistered<MonCoreSmashableDoors>({ DIE });
	ExpectRegistered<NjColeNPC>({ EMOTE_RECEIVED, MISSION_DIALOGUE_OK }, true);
	ExpectRegistered<NjDragonEmblemChestServer>({ REQUEST_USE });
	ExpectRegistered<NjGarmadonCelebration>({ COLLISION_PHANTOM });
	ExpectRegistered<NjScrollChestServer>({ REQUEST_USE });
	ExpectRegistered<NjWuNPC>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<OldManNPC>({ REQUEST_USE });
	ExpectRegistered<RainOfArrows>({ TIMER_DONE });
	ExpectRegistered<NjMonastryBossInstance>({ ZONE_LOADED_INFO, PLAYER_LOADED, PLAYER_EXIT }, true);
}

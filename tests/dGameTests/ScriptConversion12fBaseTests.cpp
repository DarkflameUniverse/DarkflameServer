#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDComponentsRegistryTable.h"
#include "CDItemComponentTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryComponent.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "eMissionState.h"
#include "eReplicaComponentType.h"
#include "ActivityManager.h"
#include "02_server/Minigame/General/MinigameTreasureChestServer.h"
#include "02_server/Map/AG_Spider_Queen/ZoneAgSpiderQueen.h"
#include "02_server/Map/Property/NS_Med/ZoneNsMedProperty.h"
#include "02_server/Map/NS/Waves/ZoneNsWaves.h"
#include "zone/AG/ZoneAgSurvival.h"
#include "NtFactionSpyServer.h"
#include "02_server/Map/NT/NtBcSubmitServer.h"
#include "02_server/Map/NT/NtDukeServer.h"
#include "02_server/Map/NT/NtHaelServer.h"
#include "02_server/Map/NT/NtOverbuildServer.h"
#include "02_server/Map/NT/NtVandaServer.h"
#include "NPCAddRemoveItem.h"
#include "02_server/Map/njhub/NjNPCMissionSpinjitzuServer.h"
#include "02_server/Map/njhub/NjJayMissionItems.h"
#include "02_server/Map/njhub/NjColeNPC.h"
#include "02_server/Map/njhub/NjNyaMissionitems.h"
#include "BaseWavesGenericEnemy.h"
#include "02_server/Enemy/General/BaseEnemyApe.h"
#include "02_server/Enemy/Waves/WaveBossApe.h"
#include "02_server/Enemy/Waves/WaveBossHammerling.h"
#include "02_server/Enemy/Survival/AgSurvivalMech.h"

// The base classes 50.12f converted and the classes with two script parents (diamonds). A diamond registers each
// message once: its parents' RegisterMessages in declaration order, then its own handlers, which replace a parent's for
// the same message; where both parents handle a message, its handler runs both parents' logic in the old order.
class ScriptConversion12fBaseTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ItemSets (setID INTEGER, itemIDs TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Missions (id INTEGER, isMission INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS PlayerFlags (id INTEGER, SessionOnly INTEGER, OnlySetByServer INTEGER, SessionZoneOnly INTEGER);");
	}
	void TearDown() override {
		for (const auto& entity : entities) {
			Game::entityManager->_removeEntity(entity->GetObjectID());
			entity->SetCharacter(nullptr);
		}
		entities.clear();
		characters.clear();
		TearDownDependencies();
	}

	template<typename T>
	static ScriptComponent* Attach(Entity& object, T& script) {
		auto* const component = object.AddComponent<ScriptComponent>(-1, "", false);
		component->SetScript(&script);
		return component;
	}

	template<typename T>
	void ExpectRegistered(const std::vector<MessageType::Game>& messages) {
		T script;
		info.lot = 0;
		Entity object(0x1000000000000040LL, info);
		auto* const component = Attach(object, script);
		EXPECT_FALSE(component->UsesLegacyHooks()) << typeid(T).name();
		for (const auto id : messages) {
			EXPECT_TRUE(component->HandlesMessage(id)) << typeid(T).name() << " " << static_cast<int>(id);
		}
	}

	// An object in the entity manager (scripts look each other up there)
	Entity* Add(const LWOOBJID id, const LOT lot, const std::vector<std::string>& groups = {}) {
		info.lot = lot;
		auto* const entity = entities.emplace_back(std::make_unique<Entity>(id, info)).get();
		entity->GetGroups() = groups;
		Game::entityManager->_addEntity(entity);
		return entity;
	}

	static void FireEvent(Entity& object, Entity* sender, const std::u16string& args) {
		GameMessages::FireEventServerSideEvent event;
		event.sender = sender;
		event.msg.args = args;
		ScriptComponent::Forward(object, event);
	}

	static void Timer(Entity& object, const std::string& name) {
		GameMessages::TimerDone timer;
		timer.name = name;
		object.HandleMsg(timer);
	}

	static dServerMock& Server() { return *static_cast<dServerMock*>(Game::server); }

	std::vector<std::unique_ptr<Entity>> entities;
	std::vector<std::unique_ptr<Character>> characters;
};

TEST_F(ScriptConversion12fBaseTests, ActivityAndPropertyBasesRegisterTheirMessages) {
	using enum MessageType::Game;
	ExpectRegistered<ActivityManager>({ TIMER_DONE });
	ExpectRegistered<MinigameTreasureChestServer>({ TIMER_DONE, REQUEST_USE });
	ExpectRegistered<ZoneAgSurvival>({ TIMER_DONE, ZONE_LOADED_INFO, PLAYER_LOADED, PLAYER_EXIT, FIRE_EVENT_SERVER_SIDE, PLAYER_DIED, MESSAGE_BOX_RESPOND });
	ExpectRegistered<ZoneNsWaves>({ TIMER_DONE, ZONE_LOADED_INFO, PLAYER_LOADED, PLAYER_EXIT, FIRE_EVENT_SERVER_SIDE, PLAYER_DIED, MESSAGE_BOX_RESPOND });
	ExpectRegistered<ZoneNsMedProperty>({ FIRE_EVENT_SERVER_SIDE, PLAYER_LOADED, PLAYER_EXIT, ZONE_PROPERTY_MODEL_PLACED, TIMER_DONE });
	ExpectRegistered<ZoneAgProperty>({ FIRE_EVENT_SERVER_SIDE, PLAYER_LOADED, PLAYER_EXIT, TIMER_DONE, ZONE_PROPERTY_MODEL_PLACED,
		ZONE_PROPERTY_MODEL_PICKED_UP, ZONE_PROPERTY_MODEL_REMOVED, ZONE_PROPERTY_MODEL_REMOVED_WHILE_EQUIPPED, ZONE_PROPERTY_MODEL_ROTATED,
		ZONE_PROPERTY_MODEL_EQUIPPED });
	// Diamond: ZoneAgProperty's messages and ActivityManager's (TimerDone, its own handler)
	ExpectRegistered<ZoneAgSpiderQueen>({ FIRE_EVENT_SERVER_SIDE, PLAYER_LOADED, PLAYER_EXIT, TIMER_DONE, ZONE_PROPERTY_MODEL_PLACED,
		ZONE_PROPERTY_MODEL_PICKED_UP, ZONE_PROPERTY_MODEL_REMOVED, ZONE_PROPERTY_MODEL_REMOVED_WHILE_EQUIPPED, ZONE_PROPERTY_MODEL_ROTATED,
		ZONE_PROPERTY_MODEL_EQUIPPED });
}

// ZoneAgSpiderQueen: both parents handle TimerDone; its own handler (as its old override) answers once and hands the
// property's timers to ZoneAgProperty. Its FireEvent handler plays the clear cinematic once.
TEST_F(ScriptConversion12fBaseTests, SpiderQueenZoneHandlesEachMessageOnce) {
	ZoneAgSpiderQueen script;
	auto* const zone = Add(70368744177662, 0);
	auto* const boss = Add(0x1000, 14381, { "SpiderBoss" });
	Attach(*zone, script);
	script.SetGameVariables(zone);

	// Nothing spawned yet: ZoneAgProperty's RetrieveZoneData starts its retry timers
	FireEvent(*zone, boss, u"RetrieveZoneData");
	EXPECT_EQ(zone->GetVar<LWOOBJID>(u"SpiderBossID"), boss->GetObjectID());
	zone->Update(0.0f);
	EXPECT_TRUE(zone->HasTimer("ProcessGroupObj_ScreamEmitter"));

	Add(0x1002, 14383, { "Spider_Scream" });
	Timer(*zone, "ProcessGroupObj_ScreamEmitter");
	EXPECT_EQ(boss->GetVar<LWOOBJID>(u"ScreamEmitter"), 0x1002);

	Server().ClearSentPackets();
	FireEvent(*zone, boss, u"ClearProperty");
	EXPECT_EQ(Server().GetSentPackets().size(), 1u);
	zone->Update(0.0f);
	EXPECT_TRUE(zone->HasTimer("tornadoOff"));
}

// The Nexus Tower spies: NtFactionSpyServer handles ProximityUpdate and CinematicUpdate, NtBcSubmitServer
// MissionDialogueOK; no message is handled by both, so Hael and Overbuild register both parents' handlers and Duke
// replaces NtBcSubmitServer's MissionDialogueOK with its own (which still runs NtBcSubmitServer's after the sword)
TEST_F(ScriptConversion12fBaseTests, NexusTowerSpiesRegisterBothParents) {
	using enum MessageType::Game;
	ExpectRegistered<NtFactionSpyServer>({ PROXIMITY_UPDATE, CINEMATIC_UPDATE });
	ExpectRegistered<NtBcSubmitServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<NtDukeServer>({ PROXIMITY_UPDATE, CINEMATIC_UPDATE, MISSION_DIALOGUE_OK });
	ExpectRegistered<NtHaelServer>({ PROXIMITY_UPDATE, CINEMATIC_UPDATE, MISSION_DIALOGUE_OK });
	ExpectRegistered<NtOverbuildServer>({ PROXIMITY_UPDATE, CINEMATIC_UPDATE, MISSION_DIALOGUE_OK });
	ExpectRegistered<NtVandaServer>({ MISSION_DIALOGUE_OK });
}

// NjJayMissionItems: both parents handle MissionDialogueOK; its handler runs NjNPCMissionSpinjitzuServer's then
// NPCAddRemoveItem's, each once
TEST_F(ScriptConversion12fBaseTests, JayRunsBothParentsMissionDialogueOnce) {
	using enum MessageType::Game;
	ExpectRegistered<NjNPCMissionSpinjitzuServer>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<NjJayMissionItems>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<NjColeNPC>({ MISSION_DIALOGUE_OK });
	ExpectRegistered<NjNyaMissionitems>({ MISSION_DIALOGUE_OK });

	constexpr LOT SCROLL = 14474; // removed when mission 1789 is handed in
	const auto componentID = static_cast<uint32_t>(96000 + SCROLL);
	auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();
	registry.insert_or_assign(static_cast<uint64_t>(SCROLL), componentID);
	registry.insert_or_assign(static_cast<uint64_t>(eReplicaComponentType::ITEM) << 32 | static_cast<uint64_t>(SCROLL), componentID);
	CDItemComponent item{};
	item.id = componentID;
	item.stackSize = 999;
	CDClientManager::GetEntriesMutable<CDItemComponentTable>().insert_or_assign(componentID, item);

	registry.insert_or_assign(static_cast<uint64_t>(1), 0);
	auto* const player = Add(0x1000000000000001LL, 1);
	auto* const inventory = player->AddComponent<InventoryComponent>(-1);
	auto* const character = characters.emplace_back(std::make_unique<Character>(1, nullptr)).get();
	player->SetCharacter(character);
	player->AddComponent<CharacterComponent>(-1, character, UNASSIGNED_SYSTEM_ADDRESS)->InitializeStatisticsFromString("");
	inventory->AddItem(SCROLL, 2, eLootSourceType::NONE);
	ASSERT_EQ(inventory->GetLotCount(SCROLL), 2u);

	NjJayMissionItems script;
	auto* const jay = Add(0x1000000000000050LL, 0);
	jay->SetVar<std::u16string>(u"element", u"lightning");
	Attach(*jay, script);
	static_cast<CppScripts::Script&>(script).OnStartup(jay);

	const auto dialogueOK = [&](const int32_t missionID) {
		GameMessages::MissionDialogueOKEvent event;
		event.sender = player;
		event.msg.missionID = missionID;
		event.msg.iMissionState = eMissionState::READY_TO_COMPLETE;
		ScriptComponent::Forward(*jay, event);
	};

	// NPCAddRemoveItem: one scroll taken
	dialogueOK(1789);
	EXPECT_EQ(inventory->GetLotCount(SCROLL), 1u);

	// NjNPCMissionSpinjitzuServer runs first: it looks the element up (an unknown one throws, as before), so with one
	// it does not know NPCAddRemoveItem never gets to take a scroll
	jay->SetVar<std::u16string>(u"element", u"unknown");
	EXPECT_THROW(dialogueOK(1789), std::out_of_range);
	EXPECT_EQ(inventory->GetLotCount(SCROLL), 1u);
}

// Hears its object's death
class DeathRecorder : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
		registrar.Register<&DeathRecorder::OnDie>();
	}
	void OnDie(Entity* self, GameMessages::DieEvent& event) { ++deaths; }
	int32_t deaths = 0;
};

// WaveBossApe: both parents handle Die; its handler runs BaseWavesGenericEnemy's (the zone control's Survival_Update,
// skipped here: the test zone has no zone control object) then BaseEnemyApe's (smash the quickbuild anchor), once
TEST_F(ScriptConversion12fBaseTests, WaveBossApeRunsBothParentsDeathOnce) {
	using enum MessageType::Game;
	ExpectRegistered<BaseWavesGenericEnemy>({ DIE });
	ExpectRegistered<BaseEnemyApe>({ DIE, CAST_SKILL, ON_HIT, TIMER_DONE, FIRE_EVENT_SERVER_SIDE, CHILD_REMOVED });
	ExpectRegistered<WaveBossApe>({ DIE, CAST_SKILL, ON_HIT, TIMER_DONE, FIRE_EVENT_SERVER_SIDE, CHILD_REMOVED });
	ExpectRegistered<WaveBossHammerling>({ DIE, FIRE_EVENT_SERVER_SIDE });
	ExpectRegistered<AgSurvivalMech>({ DIE });

	DeathRecorder anchorScript;
	auto* const anchor = Add(0x1000000000000060LL, 12900);
	Attach(*anchor, anchorScript);

	WaveBossApe script;
	auto* const ape = Add(0x1000000000000061LL, 0);
	Attach(*ape, script);
	ape->SetVar<LWOOBJID>(u"QB", anchor->GetObjectID());
	auto* const killer = Add(0x1000000000000062LL, 0);

	GameMessages::DieEvent die;
	die.sender = killer;
	ape->HandleMsg(die);

	EXPECT_EQ(anchorScript.deaths, 1);
}

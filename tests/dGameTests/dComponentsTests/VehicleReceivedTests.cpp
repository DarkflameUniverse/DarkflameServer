#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "CDComponentsRegistryTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CppScripts.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "HavokVehiclePhysicsComponent.h"
#include "PossessableComponent.h"
#include "RacingControlComponent.h"
#include "RacingMessages.h"
#include "ModuleAssemblyComponent.h"
#include "ReceivedMsg.h"
#include "ScriptComponent.h"
#include "ScriptMessages.h"
#include "SkillComponent.h"
#include "SkillMessages.h"
#include "CDObjectSkillsTable.h"
#include "ai/RACING/OBJECTS/RaceWeaponPowerupServer.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

using namespace GameMessageTestUtils;

namespace {
	// Counts the "powerup" events of a pickup
	class PickupProbe final : public CppScripts::Script {
	public:
		int powerups = 0;
		LWOOBJID lastDriver = LWOOBJID_EMPTY;
		void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override {
			registrar.Register<&PickupProbe::OnFireEventServerSide>();
		}
		void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
			if (GeneralUtils::UTF16ToWTF8(event.msg.args) != "powerup") return;
			++powerups;
			lastDriver = event.sender->GetObjectID();
		}
	};
}

// What a driver's client tells the vehicle it drives (a race car): the vehicle only hears of the driver's own client
class VehicleReceivedTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID VEHICLE = 0x1000000000000040LL;
	static constexpr LWOOBJID PICKUP = 0x1000000000000050LL;

	std::unique_ptr<Entity> player;
	std::unique_ptr<Entity> other;
	std::unique_ptr<Entity> vehicle;
	std::unique_ptr<Entity> pickup;
	std::unique_ptr<Character> character;
	std::unique_ptr<Character> otherCharacter;
	PickupProbe probe;
	Entity* zoneControl{};

	static SystemAddress OtherAddress() {
		auto address = ClientAddress();
		address.port = 2004;
		return address;
	}

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PossessableComponent (id INTEGER, possessionType INTEGER, depossessOnHit INTEGER, skillSet INTEGER);");
		auto& registry = CDClientManager::GetEntriesMutable<CDComponentsRegistryTable>();

		info.lot = 1;
		registry.insert_or_assign(static_cast<uint64_t>(info.lot), 0);
		player = std::make_unique<Entity>(PLAYER, info);
		character = std::make_unique<Character>(1, nullptr);
		player->SetCharacter(character.get());
		player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress())->InitializeStatisticsFromString("");
		other = std::make_unique<Entity>(PLAYER + 1, info);
		otherCharacter = std::make_unique<Character>(2, nullptr);
		other->SetCharacter(otherCharacter.get());
		other->AddComponent<CharacterComponent>(-1, otherCharacter.get(), OtherAddress())->InitializeStatisticsFromString("");

		info.lot = 8092;
		vehicle = std::make_unique<Entity>(VEHICLE, info);
		vehicle->AddComponent<PossessableComponent>(-1)->SetPossessor(PLAYER);
		vehicle->AddComponent<HavokVehiclePhysicsComponent>(-1);
		vehicle->AddComponent<ModuleAssemblyComponent>(-1)->SetAssemblyPartsLOTs(u"8128+8130");
		info.lot = 0;
		pickup = std::make_unique<Entity>(PICKUP, info);
		pickup->AddComponent<ScriptComponent>(-1)->SetScript(&probe);
		for (auto* const entity : { player.get(), other.get(), vehicle.get(), pickup.get() }) Game::entityManager->_addEntity(entity);

		info.lot = 999;
		zoneControl = Game::entityManager->CreateEntity(info, nullptr, nullptr, true, 0x3FFF'FFFFFFFELL);
		ASSERT_NE(zoneControl, nullptr);
	}

	// The zone is a race
	void StartRace() {
		if (!zoneControl->GetComponent<RacingControlComponent>()) zoneControl->AddComponent<RacingControlComponent>(-1);
	}

	void TearDown() override {
		for (const auto id : { PLAYER, PLAYER + 1, VEHICLE, PICKUP }) Game::entityManager->_removeEntity(id);
		player->SetCharacter(nullptr);
		other->SetCharacter(nullptr);
		pickup.reset();
		vehicle.reset();
		other.reset();
		player.reset();
		character.reset();
		otherCharacter.reset();
		TearDownDependencies();
	}

	template<typename Msg>
	bool Deliver(Msg msg, Entity& target, Entity* const sender, const SystemAddress& address) {
		msg.target = target.GetObjectID();
		GameMessages::NetGameMsgEvent<Msg> event(msg);
		event.sysAddr = address;
		event.sender = sender;
		return target.HandleMsg(event);
	}

	GameMessages::VehicleNotifyHitImaginationServer Hit(const LWOOBJID id = PICKUP) {
		GameMessages::VehicleNotifyHitImaginationServer msg;
		msg.pickupObjID = id;
		return msg;
	}
};

TEST_F(VehicleReceivedTests, PickupIsReportedByTheDriver) {
	StartRace();
	// Another player's client, or an address with no player, reports nothing
	EXPECT_FALSE(Deliver(Hit(), *vehicle, other.get(), OtherAddress()));
	auto stranger = ClientAddress();
	stranger.port = 2005;
	EXPECT_FALSE(Deliver(Hit(), *vehicle, nullptr, stranger));
	EXPECT_EQ(probe.powerups, 0);

	EXPECT_TRUE(Deliver(Hit(), *vehicle, player.get(), ClientAddress()));
	EXPECT_EQ(probe.powerups, 1);
	// The driver is credited, not the car
	EXPECT_EQ(probe.lastDriver, PLAYER);
}

TEST_F(VehicleReceivedTests, OnlyPickupsOfARaceTrackAreUsedUp) {
	StartRace();
	// A player, the vehicle itself or an unknown object is no pickup
	EXPECT_FALSE(Deliver(Hit(PLAYER + 1), *vehicle, player.get(), ClientAddress()));
	EXPECT_FALSE(Deliver(Hit(VEHICLE), *vehicle, player.get(), ClientAddress()));
	EXPECT_FALSE(Deliver(Hit(PICKUP + 7), *vehicle, player.get(), ClientAddress()));
	EXPECT_EQ(probe.powerups, 0);
}

TEST_F(VehicleReceivedTests, NoRaceNoPickups) {
	EXPECT_FALSE(Deliver(Hit(), *vehicle, player.get(), ClientAddress()));
	EXPECT_EQ(probe.powerups, 0);
}

// Sent by the server itself (no client): the vehicle's driver is credited without a sender check
TEST_F(VehicleReceivedTests, ServerInternalSendsAreNotChecked) {
	StartRace();
	auto msg = Hit();
	msg.target = VEHICLE;
	GameMessages::NetGameMsgEvent<GameMessages::VehicleNotifyHitImaginationServer> event(msg);
	EXPECT_TRUE(vehicle->HandleMsg(event));
	EXPECT_EQ(probe.powerups, 1);
}

// The three notices the client sends of its wheels and boosts are taken and answered with nothing
TEST_F(VehicleReceivedTests, WheelAndBoostNoticesAreTakenQuietly) {
	const auto before = static_cast<dServerMock*>(Game::server)->GetSentPackets().size();
	EXPECT_TRUE(Deliver(GameMessages::VehicleSetWheelLockState{}, *vehicle, player.get(), ClientAddress()));
	EXPECT_TRUE(Deliver(GameMessages::VehicleNotifyServerAddPassiveBoostAction{}, *vehicle, player.get(), ClientAddress()));
	EXPECT_TRUE(Deliver(GameMessages::VehicleNotifyServerRemovePassiveBoostAction{}, *vehicle, player.get(), ClientAddress()));
	EXPECT_EQ(static_cast<dServerMock*>(Game::server)->GetSentPackets().size(), before);
	// Objects without the physics component do not take them
	EXPECT_FALSE(Deliver(GameMessages::VehicleSetWheelLockState{}, *pickup, player.get(), ClientAddress()));
}

// A client asks for the parts of a car: the answer goes to everyone, for the car its player drives
TEST_F(VehicleReceivedTests, AssemblyQueryIsAnsweredForTheDriversCar) {
	auto stranger = ClientAddress();
	stranger.port = 2005;
	const auto answers = [] { return SentGameMessages<GameMessages::ModuleAssemblyDBDataForClient>(static_cast<dServerMock*>(Game::server)->GetSentPackets()); };

	// Not the car of this player, and no race to make it a car of: nothing is answered
	EXPECT_FALSE(Deliver(GameMessages::ModuleAssemblyQueryData{}, *vehicle, other.get(), OtherAddress()));
	EXPECT_FALSE(Deliver(GameMessages::ModuleAssemblyQueryData{}, *vehicle, nullptr, stranger));
	EXPECT_TRUE(answers().empty());

	EXPECT_TRUE(Deliver(GameMessages::ModuleAssemblyQueryData{}, *vehicle, player.get(), ClientAddress()));
	const auto sent = answers();
	ASSERT_EQ(sent.size(), 1u);
	EXPECT_EQ(sent[0].target, VEHICLE);
	EXPECT_EQ(sent[0].blob, u"8128;8130;");

	// A server-internal query is not checked
	GameMessages::ModuleAssemblyQueryData msg;
	msg.target = VEHICLE;
	GameMessages::NetGameMsgEvent<GameMessages::ModuleAssemblyQueryData> event(msg);
	EXPECT_TRUE(vehicle->HandleMsg(event));
	EXPECT_EQ(answers().size(), 2u);

	// Objects without an assembly take nothing
	EXPECT_FALSE(Deliver(GameMessages::ModuleAssemblyQueryData{}, *pickup, player.get(), ClientAddress()));
}

// A weapon pickup (TEST CAR LANDMINE POWERUP): the driver's car gets the pickup's weapon skill for the casts its
// script answers (3), told to the driver in slot 0, and the pickup is used up
TEST_F(VehicleReceivedTests, WeaponPickupGivesTheCarItsWeapon) {
	StartRace();
	CDClientManager::GetEntriesMutable<CDObjectSkillsTable>().push_back({ 14050, 412, 6, 0 });
	auto* const skills = vehicle->AddComponent<SkillComponent>(-1);
	RaceWeaponPowerupServer landmines(3);
	info.lot = 14050;
	Entity weapon(PICKUP + 1, info);
	weapon.AddComponent<ScriptComponent>(-1)->SetScript(&landmines);
	Game::entityManager->_addEntity(&weapon);

	GameMessages::VehicleNotifyHitWeaponPowerupServer hit;
	hit.pickupObjID = PICKUP + 1;
	// Not the driver: nothing
	EXPECT_FALSE(Deliver(hit, *vehicle, other.get(), OtherAddress()));
	EXPECT_FALSE(skills->HasTemporarySkill(412));

	const auto sent = Capture([&] { EXPECT_TRUE(Deliver(hit, *vehicle, player.get(), ClientAddress())); });
	EXPECT_EQ(skills->GetTimesCanCast(412), 3);
	const auto adds = SentGameMessages<GameMessages::AddSkill>(sent);
	ASSERT_EQ(adds.size(), 1u);
	EXPECT_EQ(adds[0].target, VEHICLE);
	EXPECT_EQ(adds[0].skillID, 412u);
	EXPECT_EQ(adds[0].iTimesCanCast, 3);
	EXPECT_TRUE(adds[0].temporary);
	EXPECT_EQ(static_cast<int32_t>(adds[0].slotID), 0);

	// An object with no weapon skill gives nothing
	hit.pickupObjID = PICKUP;
	EXPECT_FALSE(Deliver(hit, *vehicle, player.get(), ClientAddress()));
	// A pickup already taken by another racer is gone
	hit.pickupObjID = PICKUP + 9;
	EXPECT_FALSE(Deliver(hit, *vehicle, player.get(), ClientAddress()));

	Game::entityManager->_removeEntity(PICKUP + 1);
	std::erase_if(CDClientManager::GetEntriesMutable<CDObjectSkillsTable>(), [](const CDObjectSkills& entry) { return entry.castOnType == 6; });
}

// The two original pickup scripts' counts: missiles 2, landmines 3
TEST_F(VehicleReceivedTests, WeaponPickupScriptsAnswerTheirCasts) {
	for (const int32_t times : { 2, 3 }) {
		RaceWeaponPowerupServer script(times);
		info.lot = 14012;
		Entity weapon(PICKUP + 2, info);
		weapon.AddComponent<ScriptComponent>(-1)->SetScript(&script);
		GameMessages::VehicleGetWeaponPowerupStats stats;
		stats.target = weapon.GetObjectID();
		weapon.HandleMsg(stats);
		EXPECT_EQ(stats.iTimesCanCast, times);
		EXPECT_EQ(stats.iSkillID, -1);
	}
}

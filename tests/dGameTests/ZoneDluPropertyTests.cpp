// The generic zone script of properties with no script of their own: the vendor plaque goes once the property is
// claimed, the client's property script learns the renter, and nothing else (no missions, flags or spawners)
#include "GameDependencies.h"
#include <gtest/gtest.h>

#include "CDClientDatabase.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "MissionComponent.h"
#include "PropertyManagementComponent.h"
#include "ScriptComponent.h"
#include "02_server/DLU/ZoneDluProperty.h"
#include "MessageIdentifiers.h"

#include <memory>

class ZoneDluPropertyTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID OWNER = 0x1000000000000101LL;
	static constexpr LWOOBJID VISITOR = 0x1000000000000102LL;
	static constexpr uint16_t VENDOR_NETWORK_ID = 77;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyTemplate (id INTEGER, mapID INTEGER, path TEXT, spawnName TEXT, minimumPrice INTEGER, rentDuration INTEGER, durationType INTEGER, reputationPerMinute INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE PropertyEntranceComponent (mapID INTEGER, propertyName TEXT);");
		CDClientDatabase::ExecuteDML("CREATE TABLE Missions (id INTEGER, isMission INTEGER);");
		zoneControl = Add(0x3FFFFFFFFFFELL, 2365);
		zoneControl->AddComponent<ScriptComponent>(-1, "", false)->SetScript(&script);
		script.OnStartup(zoneControl);
		vendor = Add(0x0000400000000010LL, 9628, { "PropertyVendor" });
		vendor->SetNetworkId(VENDOR_NETWORK_ID);
		plaque = Add(0x0000400000000011LL, 3315, { "PropertyPlaque" });
	}

	void TearDown() override {
		for (const auto& entity : entities) Game::entityManager->_removeEntity(entity->GetObjectID());
		entities.clear();
		TearDownDependencies();
	}

	Entity* Add(const LWOOBJID id, const LOT lot, const std::vector<std::string>& groups = {}) {
		info.lot = lot;
		auto* const entity = entities.emplace_back(std::make_unique<Entity>(id, info)).get();
		entity->GetGroups() = groups;
		Game::entityManager->_addEntity(entity);
		return entity;
	}

	Entity* Player(const LWOOBJID id) {
		auto* const player = Add(id, 1);
		player->AddComponent<MissionComponent>(-1);
		return player;
	}

	// Whether the vendor plaque was taken down for every client
	static bool VendorDestructed() {
		for (const auto& packet : static_cast<dServerMock*>(Game::server)->GetSentPackets()) {
			if (packet.bytes.size() >= 3 && packet.bytes[0] == ID_REPLICA_MANAGER_DESTRUCTION
				&& ((packet.bytes[1] | (packet.bytes[2] << 8)) == VENDOR_NETWORK_ID || ((packet.bytes[1] << 8) | packet.bytes[2]) == VENDOR_NETWORK_ID) && packet.broadcast) return true;
		}
		return false;
	}

	ZoneDluProperty script;
	Entity* zoneControl{};
	Entity* vendor{};
	Entity* plaque{};
	std::vector<std::unique_ptr<Entity>> entities;
};

TEST_F(ZoneDluPropertyTests, ReadsThePlaqueGroupsAndNothingElse) {
	EXPECT_EQ(zoneControl->GetVar<std::string>(u"PropertyVendorGroup"), "PropertyVendor");
	EXPECT_EQ(zoneControl->GetVar<std::string>(u"PropertyPlaqueGroup"), "PropertyPlaque");
	// No zone flags, missions or spawner networks
	EXPECT_EQ(zoneControl->GetVar<uint32_t>(u"brickLinkMissionIDFlag"), 0u);
	EXPECT_EQ(zoneControl->GetVar<int32_t>(u"defeatedProperyFlag"), 0);
	EXPECT_EQ(zoneControl->GetVar<int32_t>(u"placedModelFlag"), 0);
	EXPECT_EQ(zoneControl->GetVar<std::string>(u"PropObjsSpawner"), "");
	EXPECT_TRUE(zoneControl->GetVar<std::vector<std::string>>(u"EnemiesSpawner").empty());
}

TEST_F(ZoneDluPropertyTests, ClaimTakesTheVendorDownAndNamesTheRenter) {
	auto* const owner = Player(OWNER);
	script.OnZonePropertyRented(zoneControl, owner);
	EXPECT_TRUE(VendorDestructed());
	EXPECT_EQ(zoneControl->GetVar<LWOOBJID>(u"PropertyOwner"), OWNER);
	EXPECT_EQ(zoneControl->GetNetworkVar<std::string>(u"renter"), std::to_string(OWNER));
	EXPECT_FALSE(zoneControl->GetNetworkVar<bool>(u"unclaimed"));
	// The claim completes no mission (the stock scripts' brick-link one) and the management plaque stays
	EXPECT_TRUE(owner->GetComponent<MissionComponent>()->GetMissions().empty());
	EXPECT_NE(Game::entityManager->GetEntity(plaque->GetObjectID()), nullptr);
}

TEST_F(ZoneDluPropertyTests, UnclaimedLoadKeepsTheVendor) {
	auto* const visitor = Player(VISITOR);
	GameMessages::PlayerLoadedEvent loaded;
	loaded.sender = visitor;
	script.OnPlayerLoaded(zoneControl, loaded);
	EXPECT_FALSE(VendorDestructed());
	EXPECT_TRUE(zoneControl->GetNetworkVar<bool>(u"unclaimed"));
	EXPECT_TRUE(visitor->GetComponent<MissionComponent>()->GetMissions().empty());
}

TEST_F(ZoneDluPropertyTests, ClaimedLoadTakesTheVendorDown) {
	auto* const property = plaque->AddComponent<PropertyManagementComponent>(-1);
	property->SetOwnerId(OWNER);
	auto* const owner = Player(OWNER);
	GameMessages::PlayerLoadedEvent loaded;
	loaded.sender = owner;
	script.OnPlayerLoaded(zoneControl, loaded);
	EXPECT_TRUE(VendorDestructed());
	EXPECT_EQ(zoneControl->GetNetworkVar<std::string>(u"renter"), std::to_string(OWNER));
	EXPECT_EQ(zoneControl->GetNetworkVar<LWOOBJID>(u"PropertyOwnerID"), OWNER);
	EXPECT_TRUE(owner->GetComponent<MissionComponent>()->GetMissions().empty());
}

TEST_F(ZoneDluPropertyTests, MapWithoutPlaquesIsFine) {
	// A Headspace has no vendor (it is claimed on the owner's first entry) and may have no plaque group at all
	Game::entityManager->_removeEntity(vendor->GetObjectID());
	Game::entityManager->_removeEntity(plaque->GetObjectID());
	auto* const owner = Player(OWNER);
	script.OnZonePropertyRented(zoneControl, owner);
	GameMessages::PlayerLoadedEvent loaded;
	loaded.sender = owner;
	script.OnPlayerLoaded(zoneControl, loaded);
	EXPECT_FALSE(VendorDestructed());
	EXPECT_EQ(zoneControl->GetNetworkVar<std::string>(u"renter"), std::to_string(OWNER));
	// No timers left polling for a plaque that will never come (as the base's owner check does)
	GameMessages::TimerDone timer;
	timer.name = "runPlayerLoadedAgain";
	EXPECT_NO_FATAL_FAILURE(script.OnTimerDone(zoneControl, timer));
}

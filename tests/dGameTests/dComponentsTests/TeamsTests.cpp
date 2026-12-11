// A world's view of its players' teams: the chat server's team updates (TEAM_GET_STATUS), who is on a team, and how a
// team's loot is shared (round robin, free for all, the members in range)
#include "GameDependencies.h"

#include "CDActivitiesTable.h"
#include "CDClientDatabase.h"
#include "CDClientManager.h"
#include "ChatPackets.h"
#include "ChatServerLink.h"
#include "ClientPackets.h"
#include "CDZoneTableTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ControllablePhysicsComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryMessages.h"
#include "Loot.h"
#include "dZoneManager.h"
#include "PlayerManager.h"
#include "TeamsComponent.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "PacketTestUtils.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

using namespace GameMessageTestUtils;

// The zone table's storage (CDZoneTableTable.cpp), to give the test world a team radius
namespace CDZoneTableTable {
	extern Table entries;
}

class TeamsTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID TEAM = 0x1000000000000777LL;
	static constexpr LWOOBJID A = 0x1000000000000101LL;
	static constexpr LWOOBJID B = 0x1000000000000102LL;
	static constexpr LWOOBJID C = 0x1000000000000103LL;
	// A member in another world
	static constexpr LWOOBJID AWAY = 0x1000000000000199LL;
	static constexpr LOT ITEM = 1000;
	// Where the players stand: far from the origin, where a player not in this world reads as standing
	inline static const NiPoint3 HERE{ 1000.0f, 0.0f, 1000.0f };

	struct Player {
		std::unique_ptr<Character> character;
		std::unique_ptr<Entity> entity;
	};
	std::vector<Player> players;

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		// The dropped item is an ordinary one (not a powerup)
		CDClientDatabase::ExecuteDML("CREATE TABLE Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		info.lot = 1;
		for (const auto id : { A, B, C }) AddPlayer(id);
	}

	void TearDown() override {
		DeleteTeam(TEAM);
		CDZoneTableTable::entries.erase(Game::zoneManager->GetZoneID().GetMapID());
		for (auto& player : players) {
			Game::entityManager->_removeEntity(player.entity->GetObjectID());
			player.entity->SetCharacter(nullptr);
		}
		players.clear();
		TearDownDependencies();
	}

	Entity& AddPlayer(const LWOOBJID id) {
		auto& player = players.emplace_back();
		player.character = std::make_unique<Character>(static_cast<uint32_t>(players.size()), nullptr);
		player.entity = std::make_unique<Entity>(id, info);
		player.entity->SetCharacter(player.character.get());
		player.entity->AddComponent<CharacterComponent>(-1, player.character.get(), ClientAddress())->InitializeStatisticsFromString("");
		player.entity->AddComponent<ControllablePhysicsComponent>(-1)->SetPosition(HERE);
		player.entity->AddComponent<TeamsComponent>(-1);
		Game::entityManager->_addEntity(player.entity.get());
		return *player.entity;
	}

	// The test world's ZoneTable teamRadius
	void SetZoneTeamRadius(const float radius) {
		CDZoneTable zone{};
		zone.teamRadius = radius;
		CDZoneTableTable::entries[Game::zoneManager->GetZoneID().GetMapID()] = zone;
	}

	Entity& Get(const LWOOBJID id) { return *Game::entityManager->GetEntity(id); }

	void MoveTo(const LWOOBJID id, const NiPoint3& position) {
		Get(id).GetComponent<ControllablePhysicsComponent>()->SetPosition(position);
	}

	// The world's handling of the chat server's update and delete
	void UpdateTeam(const LWOOBJID teamID, const char lootOption, const std::vector<LWOOBJID>& members) {
		TeamsComponent::OnTeamUpdate(teamID, static_cast<uint8_t>(lootOption), members);
	}

	void DeleteTeam(const LWOOBJID teamID) { TeamsComponent::OnTeamDeleted(teamID); }

	// The team members as the world knows them for a player (empty: not on a team)
	std::vector<LWOOBJID> MembersOf(const LWOOBJID player) {
		const auto* const team = TeamsComponent::GetTeam(player);
		return team ? team->GetMembers() : std::vector<LWOOBJID>{};
	}

	// One item dropped for `player` with their team: who it was for, and the DropClientLoot sent
	std::vector<GameMessages::DropClientLoot> DropOne(const LWOOBJID player, const bool forceFfa = false) {
		GameMessages::DropClientLoot lootMsg;
		lootMsg.item = ITEM;
		lootMsg.count = 1;
		lootMsg.spawnPos = HERE;
		return SentGameMessages<GameMessages::DropClientLoot>(PacketTestUtils::Capture([&] {
			Loot::DropItem(Get(player), lootMsg, true, forceFfa);
		}));
	}

	LWOOBJID OwnerOfOneDrop(const LWOOBJID player) {
		const auto sent = DropOne(player);
		EXPECT_FALSE(sent.empty());
		return sent.empty() ? LWOOBJID_EMPTY : sent.front().ownerID;
	}
};

TEST_F(TeamsTests, AnUpdateOfTwoOrMoreMakesATeamEveryMemberIsOn) {
	UpdateTeam(TEAM, 0, { A, B, AWAY });
	const std::vector<LWOOBJID> team{ A, B, AWAY };
	EXPECT_EQ(MembersOf(A), team);
	EXPECT_EQ(MembersOf(B), team);
	EXPECT_TRUE(MembersOf(C).empty());
}

TEST_F(TeamsTests, AnUpdateOfOneMakesNoTeam) {
	UpdateTeam(TEAM, 0, { A });
	EXPECT_TRUE(MembersOf(A).empty());
}

TEST_F(TeamsTests, AMemberWhoIsNoLongerListedLeavesTheTeam) {
	UpdateTeam(TEAM, 0, { A, B, C });
	UpdateTeam(TEAM, 0, { A, C });
	EXPECT_TRUE(MembersOf(B).empty());
	EXPECT_EQ(MembersOf(A), (std::vector<LWOOBJID>{ A, C }));
	EXPECT_EQ(MembersOf(C), (std::vector<LWOOBJID>{ A, C }));
}

// The chat server disbands a team of one; until then the last member keeps it
TEST_F(TeamsTests, TheLastMemberKeepsTheTeamUntilItIsDeleted) {
	UpdateTeam(TEAM, 0, { A, B });
	UpdateTeam(TEAM, 0, { A });
	EXPECT_EQ(MembersOf(A), std::vector<LWOOBJID>{ A });
	EXPECT_TRUE(MembersOf(B).empty());
	DeleteTeam(TEAM);
	EXPECT_TRUE(MembersOf(A).empty());
}

TEST_F(TeamsTests, DeletingTheTeamTakesEveryoneOffIt) {
	UpdateTeam(TEAM, 0, { A, B, C });
	DeleteTeam(TEAM);
	for (const auto id : { A, B, C }) EXPECT_TRUE(MembersOf(id).empty());
}

TEST_F(TeamsTests, WithoutATeamTheDropIsThePlayers) {
	EXPECT_EQ(OwnerOfOneDrop(A), A);
	EXPECT_EQ(OwnerOfOneDrop(A), A);
}

// Round robin: each item goes to the next member, starting after the first, and the turn carries over between drops
TEST_F(TeamsTests, RoundRobinGivesEachItemToTheNextMember) {
	UpdateTeam(TEAM, 0, { A, B, C });
	std::vector<LWOOBJID> owners;
	for (int i = 0; i < 5; i++) owners.push_back(OwnerOfOneDrop(A));
	EXPECT_EQ(owners, (std::vector<LWOOBJID>{ B, C, A, B, C }));
}

// Live: the turn is the team's, whoever's kill it is
TEST_F(TeamsTests, TheTurnIsTheTeamsWhoeverDrops) {
	UpdateTeam(TEAM, 0, { A, B, C });
	EXPECT_EQ(OwnerOfOneDrop(A), B);
	EXPECT_EQ(OwnerOfOneDrop(C), C);
	EXPECT_EQ(OwnerOfOneDrop(B), A);
	EXPECT_EQ(OwnerOfOneDrop(C), B);
}

TEST_F(TeamsTests, EveryMemberInTheWorldSeesTheDropButOnlyTheOwnerHasIt) {
	UpdateTeam(TEAM, 0, { A, B, C, AWAY });
	const auto sent = DropOne(A);
	ASSERT_EQ(sent.size(), 3u);
	for (const auto& msg : sent) {
		EXPECT_EQ(msg.ownerID, B);
		EXPECT_EQ(msg.lootID, sent.front().lootID);
	}
}

TEST_F(TeamsTests, TheTurnSkipsAMemberFarFromTheLoot) {
	UpdateTeam(TEAM, 0, { A, B, C });
	MoveTo(B, HERE + NiPoint3(800.0f, 0.0f, 0.0f));
	std::vector<LWOOBJID> owners;
	for (int i = 0; i < 4; i++) owners.push_back(OwnerOfOneDrop(A));
	EXPECT_EQ(owners, (std::vector<LWOOBJID>{ C, A, C, A }));
}

// As the client's TeamGetLootMembers: a member shares the loot within 250 of the player whose loot it is (it was 700
// from the loot before)
TEST_F(TeamsTests, AMemberOutsideTheTeamRadiusMissesTheirTurn) {
	UpdateTeam(TEAM, 0, { A, B, C });
	MoveTo(B, HERE + NiPoint3(300.0f, 0.0f, 0.0f));
	EXPECT_EQ(OwnerOfOneDrop(A), C);
}

TEST_F(TeamsTests, AMemberInTheTeamRadiusTakesTheirTurn) {
	UpdateTeam(TEAM, 0, { A, B, C });
	MoveTo(B, HERE + NiPoint3(0.0f, 0.0f, 249.0f));
	EXPECT_EQ(OwnerOfOneDrop(A), B);
}

// The radius is from the player, wherever the loot is
TEST_F(TeamsTests, TheTeamRadiusIsFromThePlayer) {
	UpdateTeam(TEAM, 0, { A, B, C });
	for (const auto id : { A, B, C }) MoveTo(id, HERE + NiPoint3(5000.0f, 0.0f, 0.0f));
	EXPECT_EQ(OwnerOfOneDrop(A), B);
	EXPECT_EQ(OwnerOfOneDrop(A), C);
}

// The world's ZoneTable teamRadius replaces 250 (Nimbus Station's 200, 89's 30)
TEST_F(TeamsTests, TheWorldsTeamRadiusReplacesTheDefault) {
	SetZoneTeamRadius(30.0f);
	UpdateTeam(TEAM, 0, { A, B, C });
	MoveTo(B, HERE + NiPoint3(31.0f, 0.0f, 0.0f));
	EXPECT_EQ(OwnerOfOneDrop(A), C);
	EXPECT_EQ(TeamsComponent::GetTeamRadius(Game::zoneManager->GetZoneID().GetMapID()), 30.0f);
}

// A radius below 0 (the -1 of the battle and racing worlds): every member in the world shares the loot
TEST_F(TeamsTests, ANegativeTeamRadiusTakesEveryMemberInTheWorld) {
	SetZoneTeamRadius(-1.0f);
	UpdateTeam(TEAM, 0, { A, B, C, AWAY });
	MoveTo(B, HERE + NiPoint3(10000.0f, 0.0f, 0.0f));
	EXPECT_EQ(Get(A).GetComponent<TeamsComponent>()->GetLootMembers(false), (std::vector<LWOOBJID>{ A, B, C }));
	EXPECT_EQ(OwnerOfOneDrop(A), B);
}

// A member in another world never shares the loot
TEST_F(TeamsTests, AMemberInAnotherWorldMissesTheirTurn) {
	UpdateTeam(TEAM, 0, { A, AWAY, C });
	std::vector<LWOOBJID> owners;
	for (int i = 0; i < 3; i++) owners.push_back(OwnerOfOneDrop(A));
	EXPECT_EQ(owners, (std::vector<LWOOBJID>{ C, A, C }));
	EXPECT_EQ(Get(A).GetComponent<TeamsComponent>()->GetLootMembers(false), (std::vector<LWOOBJID>{ A, C }));
}

TEST_F(TeamsTests, TheDefaultTeamRadiusIsTheClients) {
	EXPECT_EQ(TeamsComponent::DEFAULT_TEAM_RADIUS, 250.0f);
	EXPECT_EQ(TeamsComponent::GetTeamRadius(Game::zoneManager->GetZoneID().GetMapID()), 250.0f);
}

// Free for all: no owner, the same drop for every member
TEST_F(TeamsTests, FreeForAllDropsWithoutAnOwnerToEveryMember) {
	UpdateTeam(TEAM, 1, { A, B, C });
	const auto sent = DropOne(A);
	ASSERT_EQ(sent.size(), 3u);
	for (const auto& msg : sent) {
		EXPECT_EQ(msg.ownerID, LWOOBJID_EMPTY);
		EXPECT_EQ(msg.lootID, sent.front().lootID);
	}
}

// A drop forced free for all leaves the team's own option as it was
TEST_F(TeamsTests, AForcedFreeForAllDropKeepsTheTeamsOption) {
	UpdateTeam(TEAM, 0, { A, B, C });
	const auto ffa = DropOne(A, true);
	ASSERT_FALSE(ffa.empty());
	EXPECT_EQ(ffa.front().ownerID, LWOOBJID_EMPTY);
	EXPECT_EQ(OwnerOfOneDrop(A), C);
}

TEST_F(TeamsTests, AnUpdateChangesTheLootOption) {
	UpdateTeam(TEAM, 0, { A, B, C });
	UpdateTeam(TEAM, 1, { A, B, C });
	EXPECT_EQ(DropOne(A).front().ownerID, LWOOBJID_EMPTY);
	UpdateTeam(TEAM, 0, { A, B, C });
	EXPECT_NE(OwnerOfOneDrop(A), LWOOBJID_EMPTY);
}

// Each player in the world holds a copy of the team, as the client's TeamsComponent
TEST_F(TeamsTests, EveryMemberInTheWorldHoldsACopy) {
	UpdateTeam(TEAM, 1, { A, B, AWAY });
	for (const auto id : { A, B }) {
		const auto* const teams = TeamsComponent::GetTeam(id);
		ASSERT_NE(teams, nullptr);
		EXPECT_EQ(teams->GetTeamID(), TEAM);
		EXPECT_EQ(teams->GetLootOption(), 1);
		EXPECT_EQ(teams->GetMembers(), (std::vector<LWOOBJID>{ A, B, AWAY }));
		EXPECT_TRUE(teams->IsMember(AWAY));
		EXPECT_FALSE(teams->IsMember(C));
	}
	EXPECT_EQ(TeamsComponent::GetTeam(C), nullptr);
	EXPECT_FALSE(Get(C).GetComponent<TeamsComponent>()->IsOnTeam());
}

// A member who comes into the world after the update takes the copy of a teammate already here, turn and all
TEST_F(TeamsTests, AMemberWhoArrivesLaterCopiesATeammate) {
	UpdateTeam(TEAM, 0, { A, B, AWAY });
	EXPECT_EQ(OwnerOfOneDrop(A), B);
	auto& arrived = AddPlayer(AWAY);
	const auto* const teams = arrived.GetComponent<TeamsComponent>();
	ASSERT_TRUE(teams->IsOnTeam());
	EXPECT_EQ(teams->GetMembers(), (std::vector<LWOOBJID>{ A, B, AWAY }));
	EXPECT_EQ(OwnerOfOneDrop(AWAY), AWAY);
	EXPECT_EQ(OwnerOfOneDrop(B), A);
}

// The copy holds what the client's does: the leader, whether the team is local, and where each member is
TEST_F(TeamsTests, TheCopyHoldsTheLeaderLocalFlagAndWhereEachMemberIs) {
	const auto here = Game::zoneManager->GetZoneID();
	const LWOZONEID elsewhere(1100, 7, 0);
	TeamsComponent::OnTeamUpdate(TEAM, 0, { A, B, AWAY }, B, false, { here, here, elsewhere });
	for (const auto id : { A, B }) {
		const auto* const teams = TeamsComponent::GetTeam(id);
		ASSERT_NE(teams, nullptr);
		EXPECT_EQ(teams->GetLeaderID(), B);
		EXPECT_TRUE(teams->IsLeader(B));
		EXPECT_FALSE(teams->IsLeader(A));
		EXPECT_FALSE(teams->IsLocal());
		EXPECT_EQ(teams->GetMemberZone(AWAY), elsewhere);
		EXPECT_EQ(teams->GetMemberZone(A), here);
		EXPECT_EQ(teams->GetMemberZone(C), LWOZONEID(0, 0, 0));
		EXPECT_TRUE(teams->IsOnWorldMember(A));
		EXPECT_FALSE(teams->IsOnWorldMember(AWAY));
		EXPECT_FALSE(teams->IsOnWorldMember(C));
		EXPECT_EQ(teams->GetOnWorldMembers(), (std::vector<LWOOBJID>{ A, B }));
		EXPECT_EQ(teams->GetSize(true), 2u);
		EXPECT_EQ(teams->GetSize(false), 3u);
	}

	// A promotion and a local team, as the next update has them
	TeamsComponent::OnTeamUpdate(TEAM, 0, { A, B, AWAY }, A, true, { here, here, elsewhere });
	EXPECT_TRUE(TeamsComponent::GetTeam(B)->IsLeader(A));
	EXPECT_TRUE(TeamsComponent::GetTeam(B)->IsLocal());
}

// The off-world flag is the zone: a member the chat server puts in another world is not here, even before their
// player is gone; one it puts here is, though only a loaded player shares loot
TEST_F(TeamsTests, AMemberIsInThisWorldWhenTheirZoneIsThisWorlds) {
	const auto here = Game::zoneManager->GetZoneID();
	TeamsComponent::OnTeamUpdate(TEAM, 0, { A, B, C, AWAY }, A, false, { here, LWOZONEID(1200, 1, 0), here, here });
	const auto* const teams = TeamsComponent::GetTeam(A);
	EXPECT_EQ(teams->GetOnWorldMembers(), (std::vector<LWOOBJID>{ A, C, AWAY }));
	EXPECT_EQ(teams->GetLootMembers(false), (std::vector<LWOOBJID>{ A, C }));
}

// Offline members (zone 0) are off-world
TEST_F(TeamsTests, AnOfflineMemberIsNotInThisWorld) {
	const auto here = Game::zoneManager->GetZoneID();
	TeamsComponent::OnTeamUpdate(TEAM, 0, { A, B }, A, false, { here, LWOZONEID(0, 0, 0) });
	EXPECT_EQ(TeamsComponent::GetTeam(A)->GetOnWorldMembers(), (std::vector<LWOOBJID>{ A }));
	EXPECT_EQ(TeamsComponent::GetTeam(A)->GetSize(true), 1u);
}

// A member arriving after the update copies the leader, local flag and zones, and is here in their own copy
TEST_F(TeamsTests, AMemberWhoArrivesLaterCopiesTheLeaderAndZones) {
	const auto here = Game::zoneManager->GetZoneID();
	TeamsComponent::OnTeamUpdate(TEAM, 0, { A, B, AWAY }, AWAY, false, { here, here, LWOZONEID(1100, 7, 0) });
	const auto* const teams = AddPlayer(AWAY).GetComponent<TeamsComponent>();
	ASSERT_TRUE(teams->IsOnTeam());
	EXPECT_EQ(teams->GetLeaderID(), AWAY);
	EXPECT_EQ(teams->GetMemberZone(AWAY), here);
	EXPECT_EQ(teams->GetOnWorldMembers(), (std::vector<LWOOBJID>{ A, B, AWAY }));
}

// Leaving the team forgets all of it
TEST_F(TeamsTests, LeavingForgetsTheLeaderAndZones) {
	const auto here = Game::zoneManager->GetZoneID();
	TeamsComponent::OnTeamUpdate(TEAM, 0, { A, B, C }, A, true, { here, here, here });
	TeamsComponent::OnTeamUpdate(TEAM, 0, { A, B }, A, true, { here, here });
	const auto* const left = Get(C).GetComponent<TeamsComponent>();
	EXPECT_FALSE(left->IsOnTeam());
	EXPECT_EQ(left->GetLeaderID(), LWOOBJID_EMPTY);
	EXPECT_FALSE(left->IsLocal());
	EXPECT_EQ(left->GetSize(false), 0u);
}

// The local team of an activity's world (an activity of one team of two or more players): made by the world as each
// player loads
class LocalTeamsTests : public TeamsTests {
protected:
	void SetUp() override {
		TeamsTests::SetUp();
		SetActivity(false);
	}

	void TearDown() override {
		ChatServerLink::SetObserver(nullptr);
		CDClientManager::GetEntriesMutable<CDActivitiesTable>().clear();
		TeamsTests::TearDown();
	}

	// The activity played in this world (replacing the last one): one team of one to four players
	void SetActivity(const bool noTeamLootOnDeath) {
		CDClientManager::GetEntriesMutable<CDActivitiesTable>().clear();
		CDActivities activity{};
		activity.ActivityID = 61;
		activity.instanceMapID = Game::zoneManager->GetZoneID().GetMapID();
		activity.minTeams = 1;
		activity.maxTeams = 1;
		activity.minTeamSize = 1;
		activity.maxTeamSize = 4;
		activity.noTeamLootOnDeath = noTeamLootOnDeath;
		CDClientManager::GetEntriesMutable<CDActivitiesTable>().push_back(activity);
	}

	std::vector<CapturedPacket> Load(const LWOOBJID player) {
		return PacketTestUtils::Capture([&] { Get(player).GetComponent<TeamsComponent>()->OnPlayerLoaded(); });
	}

	// The players the world told the chat server went into this activity world, from now on
	std::vector<LWOOBJID> chatEntered;
	void WatchChat() {
		chatEntered.clear();
		ChatServerLink::SetObserver([this](const LUBitStream& msg) {
			if (const auto* const entered = dynamic_cast<const ChatPackets::ActivityWorldEntered*>(&msg)) chatEntered.push_back(entered->playerID);
		});
	}

	// The team messages of type T sent, in order
	template<typename T>
	static std::vector<T> Sent(const std::vector<CapturedPacket>& packets) {
		std::vector<T> found;
		for (const auto& packet : packets) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			bitStream.IgnoreBytes(8);
			T msg;
			if (msg.Deserialize(bitStream)) found.push_back(msg);
		}
		return found;
	}

	const TeamsComponent& Copy(const LWOOBJID player) { return *Get(player).GetComponent<TeamsComponent>(); }

	static std::vector<LWOOBJID> Ids(const ClientPackets::TeamCreateLocal& msg) {
		std::vector<LWOOBJID> ids;
		for (const auto& [id, freeTrial] : msg.members) ids.push_back(id);
		return ids;
	}
};

// A world without an activity of one team of two or more players has no local team
TEST_F(TeamsTests, AWorldWithNoActivityHasNoLocalTeam) {
	EXPECT_FALSE(TeamsComponent::IsLocalTeamWorld());
	const auto sent = PacketTestUtils::Capture([&] { Get(A).GetComponent<TeamsComponent>()->OnPlayerLoaded(); });
	EXPECT_TRUE(sent.empty());
	EXPECT_FALSE(Get(A).GetComponent<TeamsComponent>()->IsLocal());
}

namespace {
	CDActivities Row(const uint32_t map, const uint32_t minTeams, const uint32_t maxTeams, const uint32_t minTeamSize, const uint32_t maxTeamSize) {
		CDActivities activity{};
		activity.instanceMapID = map;
		activity.minTeams = minTeams;
		activity.maxTeams = maxTeams;
		activity.minTeamSize = minTeamSize;
		activity.maxTeamSize = maxTeamSize;
		return activity;
	}
}

// The Activities rows (minTeams, maxTeams, minTeamSize, maxTeamSize) of the worlds live sent local teams in, and of
// the ones it did not
TEST(TeamsActivityTests, TheWorldsLiveSentLocalTeamsInAreOneTeamOfTwoOrMore) {
	EXPECT_TRUE(TeamsComponent::IsLocalTeamActivity(Row(1101, 1, 1, 1, 4))); // Avant Gardens survival
	EXPECT_TRUE(TeamsComponent::IsLocalTeamActivity(Row(1102, 1, 1, 1, 2))); // the spider queen
	EXPECT_TRUE(TeamsComponent::IsLocalTeamActivity(Row(1204, 1, 1, 1, 4))); // the Battle of Nimbus Station
	EXPECT_TRUE(TeamsComponent::IsLocalTeamActivity(Row(1402, 1, 1, 1, 4))); // the dragon
	EXPECT_TRUE(TeamsComponent::IsLocalTeamActivity(Row(2001, 1, 1, 1, 4))); // Frakjaw
}

TEST(TeamsActivityTests, RacesAndSinglePlayerActivitiesAreNot) {
	EXPECT_FALSE(TeamsComponent::IsLocalTeamActivity(Row(1203, 2, 6, 1, 1))); // a race: several teams of one
	EXPECT_FALSE(TeamsComponent::IsLocalTeamActivity(Row(1403, 2, 6, 1, 1)));
	EXPECT_FALSE(TeamsComponent::IsLocalTeamActivity(Row(1303, 2, 6, 1, 1)));
	EXPECT_FALSE(TeamsComponent::IsLocalTeamActivity(Row(1302, 1, 1, 1, 1))); // one team of one
	EXPECT_FALSE(TeamsComponent::IsLocalTeamActivity(Row(1202, 1, 1, 1, 1)));
	EXPECT_FALSE(TeamsComponent::IsLocalTeamActivity(Row(1, 0, 0, 0, 0))); // no teams given
}

// Two teams of two or more against each other: the Castle Defense prototype (51) and Siege (1401)
TEST(TeamsActivityTests, TwoTeamsOfTwoOrMoreAreLocalTeams) {
	EXPECT_TRUE(TeamsComponent::IsLocalTeamActivity(Row(51, 1, 2, 1, 3)));
	EXPECT_TRUE(TeamsComponent::IsLocalTeamActivity(Row(1401, 2, 2, 2, 4)));
}

// The world's activity decides, not its ZoneTable team radius: 1301 has a radius of -1 and no activity (not local); a
// world with a normal radius and a one team activity is
TEST_F(TeamsTests, TheWorldsActivityDecidesNotItsTeamRadius) {
	SetZoneTeamRadius(-1.0f);
	EXPECT_FALSE(TeamsComponent::IsLocalTeamWorld());

	const auto mapID = Game::zoneManager->GetZoneID().GetMapID();
	auto& activities = CDClientManager::GetEntriesMutable<CDActivitiesTable>();
	activities.push_back(Row(mapID + 1, 1, 1, 1, 4));
	EXPECT_FALSE(TeamsComponent::IsLocalTeamWorld()); // another world's

	activities.push_back(Row(mapID, 2, 6, 1, 1));
	EXPECT_FALSE(TeamsComponent::IsLocalTeamWorld()); // a race

	SetZoneTeamRadius(250.0f);
	activities.push_back(Row(mapID, 1, 1, 1, 4));
	EXPECT_TRUE(TeamsComponent::IsLocalTeamWorld());
	activities.clear();
}

// The first player in is told they are local, and has no team yet (as the client: no members)
TEST_F(LocalTeamsTests, TheFirstPlayerIsSetLocalOnly) {
	EXPECT_TRUE(TeamsComponent::IsLocalTeamWorld());
	const auto sent = Load(A);
	EXPECT_EQ(SentGameMessageIds(sent), (std::vector<MessageType::Game>{ MessageType::Game::SET_LOCAL_TEAM }));
	const auto setLocal = Sent<ClientPackets::SetLocalTeam>(sent);
	ASSERT_EQ(setLocal.size(), 1u);
	EXPECT_EQ(setLocal[0].target, A);
	EXPECT_TRUE(setLocal[0].bIsLocal);
	EXPECT_TRUE(Copy(A).IsLocal());
	EXPECT_FALSE(Copy(A).IsOnTeam());
}

// The second makes the team: both get TeamCreateLocal with the two, the first in first
TEST_F(LocalTeamsTests, TheSecondPlayerMakesTheTeamForBoth) {
	Load(A);
	const auto sent = Load(B);
	EXPECT_EQ(SentGameMessageIds(sent), (std::vector<MessageType::Game>{ MessageType::Game::SET_LOCAL_TEAM,
		MessageType::Game::TEAM_CREATE_LOCAL, MessageType::Game::TEAM_CREATE_LOCAL }));
	const auto created = Sent<ClientPackets::TeamCreateLocal>(sent);
	ASSERT_EQ(created.size(), 2u);
	EXPECT_EQ(created[0].target, B);
	EXPECT_EQ(created[1].target, A);
	for (const auto& msg : created) {
		EXPECT_EQ(Ids(msg), (std::vector<LWOOBJID>{ A, B }));
		for (const auto& member : msg.members) EXPECT_FALSE(member.second);
	}
	for (const auto id : { A, B }) {
		const auto& copy = Copy(id);
		EXPECT_TRUE(copy.IsOnTeam());
		EXPECT_TRUE(copy.IsLocal());
		EXPECT_EQ(copy.GetTeamID(), TeamsComponent::LOCAL_TEAM_ID);
		EXPECT_EQ(copy.GetLeaderID(), LWOOBJID_EMPTY);
		EXPECT_EQ(copy.GetMembers(), (std::vector<LWOOBJID>{ A, B }));
		EXPECT_EQ(copy.GetOnWorldMembers(), (std::vector<LWOOBJID>{ A, B }));
		EXPECT_EQ(copy.GetLootOption(), 0);
	}
}

// A later player gets TeamCreateLocal with everyone; the team gets TeamAddPlayer for them, with the activity's
// noTeamLootOnDeath, and no zone
TEST_F(LocalTeamsTests, ALaterPlayerIsAddedToTheFormedTeam) {
	SetActivity(true);
	Load(A);
	Load(B);
	const auto sent = Load(C);
	EXPECT_EQ(SentGameMessageIds(sent), (std::vector<MessageType::Game>{ MessageType::Game::SET_LOCAL_TEAM,
		MessageType::Game::TEAM_CREATE_LOCAL, MessageType::Game::TEAM_ADD_PLAYER, MessageType::Game::TEAM_ADD_PLAYER }));
	const auto created = Sent<ClientPackets::TeamCreateLocal>(sent);
	ASSERT_EQ(created.size(), 1u);
	EXPECT_EQ(created[0].target, C);
	EXPECT_EQ(Ids(created[0]), (std::vector<LWOOBJID>{ A, B, C }));
	const auto added = Sent<ClientPackets::TeamAddPlayer>(sent);
	ASSERT_EQ(added.size(), 2u);
	EXPECT_EQ(added[0].target, A);
	EXPECT_EQ(added[1].target, B);
	for (const auto& msg : added) {
		EXPECT_EQ(msg.i64PlayerID, C);
		EXPECT_TRUE(msg.bLocal);
		EXPECT_TRUE(msg.bNoLootOnDeath);
		EXPECT_FALSE(msg.bIsFreeTrial);
		EXPECT_EQ(msg.zoneID, LWOZONEID(0, 0, 0));
	}
	for (const auto id : { A, B, C }) {
		EXPECT_EQ(Copy(id).GetMembers(), (std::vector<LWOOBJID>{ A, B, C }));
		EXPECT_TRUE(Copy(id).GetNoLootOnDeath());
	}
}

// An activity without noTeamLootOnDeath: dead members still share
TEST_F(LocalTeamsTests, TheActivityDecidesNoLootOnDeath) {
	SetActivity(false);
	Load(A);
	Load(B);
	const auto added = Sent<ClientPackets::TeamAddPlayer>(Load(C));
	ASSERT_EQ(added.size(), 2u);
	EXPECT_FALSE(added[0].bNoLootOnDeath);
	EXPECT_FALSE(Copy(A).GetNoLootOnDeath());
}

// Loading again changes nothing
TEST_F(LocalTeamsTests, APlayerAlreadyOnTheTeamIsNotAddedAgain) {
	Load(A);
	Load(B);
	EXPECT_TRUE(Load(B).empty());
	EXPECT_EQ(Copy(A).GetMembers(), (std::vector<LWOOBJID>{ A, B }));
}

// Leaving: every member left gets TeamRemovePlayer (local, no leader) for the leaver, who gets it too when they
// asked to go; the rest keep the team in the same order
// A player's object destroyed (a disconnect or a zone change) leaves the local team: only the others are told
TEST_F(LocalTeamsTests, ADestroyedPlayerLeavesTheLocalTeam) {
	Load(A);
	Load(B);
	Load(C);
	auto it = std::ranges::find_if(players, [](const Player& p) { return p.entity->GetObjectID() == B; });
	ASSERT_NE(it, players.end());
	PlayerManager::AddPlayer(it->entity.get()); // in the world, as a login makes them
	const auto sent = PacketTestUtils::Capture([&] {
		Game::entityManager->_removeEntity(B);
		it->entity->SetCharacter(nullptr);
		players.erase(it);
	});
	const auto removed = Sent<ClientPackets::TeamRemovePlayer>(sent);
	ASSERT_EQ(removed.size(), 2u);
	EXPECT_EQ(removed[0].target, A);
	EXPECT_EQ(removed[1].target, C);
	EXPECT_EQ(Copy(A).GetMembers(), (std::vector<LWOOBJID>{ A, C }));
	EXPECT_EQ(Copy(C).GetMembers(), (std::vector<LWOOBJID>{ A, C }));
}

TEST_F(LocalTeamsTests, ALeaverIsRemovedFromEveryCopy) {
	Load(A);
	Load(B);
	Load(C);
	const auto sent = PacketTestUtils::Capture([&] { Get(B).GetComponent<TeamsComponent>()->LeaveLocalTeam(true); });
	const auto removed = Sent<ClientPackets::TeamRemovePlayer>(sent);
	ASSERT_EQ(removed.size(), 3u);
	EXPECT_EQ(removed[0].target, A);
	EXPECT_EQ(removed[1].target, C);
	EXPECT_EQ(removed[2].target, B);
	for (const auto& msg : removed) {
		EXPECT_EQ(msg.i64PlayerID, B);
		EXPECT_TRUE(msg.bLocal);
		EXPECT_EQ(msg.i64LeaderID, LWOOBJID_EMPTY);
		EXPECT_FALSE(msg.bDisband);
		EXPECT_FALSE(msg.bIsKicked);
		EXPECT_FALSE(msg.bIsLeaving);
	}
	EXPECT_EQ(Copy(A).GetMembers(), (std::vector<LWOOBJID>{ A, C }));
	EXPECT_EQ(Copy(C).GetMembers(), (std::vector<LWOOBJID>{ A, C }));
	EXPECT_FALSE(Copy(B).IsLocal());
	EXPECT_FALSE(Copy(B).IsOnTeam());

	// Gone from the world without asking: only the others are told
	const auto gone = Sent<ClientPackets::TeamRemovePlayer>(PacketTestUtils::Capture([&] { Get(C).GetComponent<TeamsComponent>()->LeaveLocalTeam(false); }));
	ASSERT_EQ(gone.size(), 1u);
	EXPECT_EQ(gone[0].target, A);
	EXPECT_EQ(Copy(A).GetMembers(), (std::vector<LWOOBJID>{ A }));
	EXPECT_TRUE(Copy(A).IsLocal());

	// Someone coming after: the one left makes a new team with them
	const auto again = Sent<ClientPackets::TeamCreateLocal>(Load(C));
	ASSERT_EQ(again.size(), 2u);
	EXPECT_EQ(Ids(again[0]), (std::vector<LWOOBJID>{ A, C }));
}

// While on the local team, a chat team's updates do not reach the player's copy (the client ignores them too)
TEST_F(LocalTeamsTests, AChatTeamDoesNotReplaceTheLocalTeam) {
	Load(A);
	Load(B);
	UpdateTeam(TEAM, 1, { A, C });
	EXPECT_EQ(Copy(A).GetTeamID(), TeamsComponent::LOCAL_TEAM_ID);
	EXPECT_EQ(Copy(A).GetMembers(), (std::vector<LWOOBJID>{ A, B }));
	EXPECT_EQ(Copy(C).GetTeamID(), TEAM);
}

// The local team shares the loot of an activity's world: round robin over its members
TEST_F(LocalTeamsTests, TheLocalTeamSharesLoot) {
	Load(A);
	Load(B);
	Load(C);
	std::vector<LWOOBJID> owners;
	for (int i = 0; i < 3; i++) owners.push_back(OwnerOfOneDrop(A));
	EXPECT_EQ(owners, (std::vector<LWOOBJID>{ B, C, A }));
}

// Going into an activity world ends the player's invite team: the world tells the chat server as the player loads
// (the one capture shows the others told right after the player's load handlers, before their own load)
TEST_F(LocalTeamsTests, LoadingIntoTheActivityWorldTellsChatToDisbandTheInviteTeam) {
	WatchChat();
	Load(A);
	Load(B);
	EXPECT_EQ(chatEntered, (std::vector<LWOOBJID>{ A, B }));
}

TEST_F(LocalTeamsTests, ALoadWhileAlreadyOnTheLocalTeamTellsChatNothingMore) {
	WatchChat();
	Load(A);
	Load(A);
	EXPECT_EQ(chatEntered, (std::vector<LWOOBJID>{ A }));
}

TEST_F(TeamsTests, LoadingIntoAnotherWorldTellsChatNothing) {
	std::vector<LWOOBJID> entered;
	ChatServerLink::SetObserver([&](const LUBitStream& msg) {
		if (const auto* const enteredMsg = dynamic_cast<const ChatPackets::ActivityWorldEntered*>(&msg)) entered.push_back(enteredMsg->playerID);
	});
	Get(A).GetComponent<TeamsComponent>()->OnPlayerLoaded();
	ChatServerLink::SetObserver(nullptr);
	EXPECT_TRUE(entered.empty());
}

// A world of two local teams (the Castle Defense prototype's activity: one or two teams of one to three)
class TwoLocalTeamsTests : public LocalTeamsTests {
protected:
	void SetUp() override {
		LocalTeamsTests::SetUp();
		auto& activities = CDClientManager::GetEntriesMutable<CDActivitiesTable>();
		activities.front().minTeams = 1;
		activities.front().maxTeams = 2;
		activities.front().maxTeamSize = 3;
		EntityInfo zoneInfo{};
		zoneInfo.lot = 14231;
		zoneControl = std::make_unique<Entity>(0x0000000000000777LL, zoneInfo);
		zoneControl->RegisterMsg(MessageType::Game::PLAYER_ADDED_TO_LOCAL_TEAM, [this](GameMessages::GameMsg& msg) {
			const auto& added = static_cast<GameMessages::PlayerAddedToLocalTeam&>(msg);
			heard.emplace_back(added.playerID, added.iTeamID);
			return true;
		});
		Game::zoneManager->_setZoneControlObject(zoneControl.get());
	}

	void TearDown() override {
		Game::zoneManager->_setZoneControlObject(nullptr);
		zoneControl.reset();
		LocalTeamsTests::TearDown();
	}

	std::unique_ptr<Entity> zoneControl;
	std::vector<std::pair<LWOOBJID, int32_t>> heard;
};

TEST_F(TwoLocalTeamsTests, TheWorldHasTwoTeams) {
	EXPECT_EQ(TeamsComponent::LocalTeamCount(), 2u);
}

// Each player joins the team with the fewest players, the first of those; the zone control object hears each
TEST_F(TwoLocalTeamsTests, PlayersAlternateBetweenTheTeams) {
	Load(A);
	Load(B);
	Load(C);
	EXPECT_EQ(heard, (std::vector<std::pair<LWOOBJID, int32_t>>{ { A, 0 }, { B, 1 }, { C, 0 } }));
	EXPECT_EQ(Copy(A).GetLocalTeamIndex(), 0u);
	EXPECT_EQ(Copy(B).GetLocalTeamIndex(), 1u);
	EXPECT_EQ(Copy(C).GetLocalTeamIndex(), 0u);
	EXPECT_EQ(Copy(A).GetMembers(), (std::vector<LWOOBJID>{ A, C }));
	EXPECT_EQ(Copy(C).GetMembers(), (std::vector<LWOOBJID>{ A, C }));
	EXPECT_EQ(Copy(B).GetMembers(), (std::vector<LWOOBJID>{ B }));
	EXPECT_EQ(Copy(A).GetTeamID(), TeamsComponent::LOCAL_TEAM_ID);
	EXPECT_FALSE(Copy(B).IsOnTeam()); // alone on the second team
	EXPECT_TRUE(Copy(B).IsLocal());
}

// Only the members of the team a player joins hear of it
TEST_F(TwoLocalTeamsTests, OnlyTheTeamHearsOfItsNewMember) {
	Load(A);
	Load(B);
	const auto sent = Load(C);
	const auto created = Sent<ClientPackets::TeamCreateLocal>(sent);
	ASSERT_EQ(created.size(), 2u);
	EXPECT_EQ(created[0].target, C);
	EXPECT_EQ(created[1].target, A);
	for (const auto& msg : created) EXPECT_EQ(Ids(msg), (std::vector<LWOOBJID>{ A, C }));
}

// The second team's ID follows the first's
TEST_F(TwoLocalTeamsTests, TheSecondTeamHasTheNextID) {
	for (const auto id : { A, B, C }) Load(id);
	AddPlayer(AWAY);
	Load(AWAY);
	EXPECT_EQ(Copy(AWAY).GetLocalTeamIndex(), 1u);
	EXPECT_EQ(Copy(B).GetMembers(), (std::vector<LWOOBJID>{ B, AWAY }));
	EXPECT_EQ(Copy(B).GetTeamID(), TeamsComponent::LOCAL_TEAM_ID + 1);
}

// A leaver is taken off their own team only
TEST_F(TwoLocalTeamsTests, ALeaverLeavesOnlyTheirTeam) {
	for (const auto id : { A, B, C }) Load(id);
	Get(C).GetComponent<TeamsComponent>()->LeaveLocalTeam(false);
	EXPECT_EQ(Copy(A).GetMembers(), (std::vector<LWOOBJID>{ A }));
	EXPECT_EQ(Copy(B).GetMembers(), (std::vector<LWOOBJID>{ B }));
	// The next player fills the first team again
	Load(C);
	EXPECT_EQ(Copy(C).GetLocalTeamIndex(), 0u);
}

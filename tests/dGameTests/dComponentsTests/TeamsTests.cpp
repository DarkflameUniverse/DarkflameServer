// A world's view of its players' teams: the chat server's team updates (TEAM_GET_STATUS), who is on a team, and how a
// team's loot is shared (round robin, free for all, the members in range)
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "CDZoneTableTable.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "ControllablePhysicsComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "InventoryMessages.h"
#include "Loot.h"
#include "dZoneManager.h"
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

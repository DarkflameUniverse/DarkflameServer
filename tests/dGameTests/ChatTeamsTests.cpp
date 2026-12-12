// The chat server's invite teams (dChatServer/TeamContainer) against its player container, with every packet it sends
// captured.
#include "ChatGuilds.h"
#include "ChatPackets.h"
#include "ClientPackets.h"
#include "GameDependencies.h"
#include "PacketTestUtils.h"
#include "PlayerContainer.h"
#include "TeamContainer.h"
#include "WorldRoutePacket.h"

#include <vector>

#include <gtest/gtest.h>

namespace Game {
	// The chat server's (ChatServer.cpp is not part of the tests)
	PlayerContainer playerContainer;
}

namespace {
	constexpr LWOOBJID ALPHA = 0x1000000000000001LL;
	constexpr LWOOBJID BRAVO = 0x1000000000000002LL;
	constexpr LWOOBJID CHARLIE = 0x1000000000000003LL;

	SystemAddress WorldAt(const uint16_t port) {
		SystemAddress address;
		address.binaryAddress = 0x0100007f;
		address.port = port;
		return address;
	}

	// What the chat server sent a player's world, in order: the TeamRemovePlayer and the TeamSetLeader messages routed
	// to the clients, and the team updates for the worlds
	struct Sent {
		std::vector<ClientPackets::TeamRemovePlayer> removes;
		std::vector<LWOOBJID> removeTargets;
		std::vector<LWOOBJID> setLeaderTargets;
		std::vector<ChatPackets::TeamUpdate> updates;
		std::vector<SystemAddress> removeWorlds;
	};

	Sent Read(const std::vector<CapturedPacket>& packets) {
		Sent sent;
		for (const auto& packet : packets) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			LUBitStream header;
			if (!header.ReadHeader(bitStream)) continue;
			if (header.internalPacketID == static_cast<uint32_t>(MessageType::Chat::TEAM_GET_STATUS)) {
				ChatPackets::TeamUpdate update;
				if (update.Deserialize(bitStream)) sent.updates.push_back(update);
				continue;
			}
			if (header.internalPacketID != static_cast<uint32_t>(MessageType::Chat::WORLD_ROUTE_PACKET)) continue;
			ChatPackets::WorldRoutePacket route;
			if (!route.Deserialize(bitStream)) continue;
			ClientPackets::TeamRemovePlayer remove;
			RakNet::BitStream copy(route.routedData.data(), route.routedData.size(), false);
			copy.IgnoreBytes(8);
			if (remove.Deserialize(copy)) {
				sent.removes.push_back(remove);
				sent.removeTargets.push_back(route.targetID);
				sent.removeWorlds.push_back(packet.sysAddr);
				continue;
			}
			ClientPackets::TeamSetLeader setLeader;
			RakNet::BitStream leaderCopy(route.routedData.data(), route.routedData.size(), false);
			leaderCopy.IgnoreBytes(8);
			if (setLeader.Deserialize(leaderCopy)) sent.setLeaderTargets.push_back(route.targetID);
		}
		return sent;
	}
}

class ChatTeamsTests : public GameDependenciesTest {
protected:
	void SetUp() override {
		SetUpDependencies();
		// A player coming online tells the guild manager
		ChatGuilds::Initialize();
		const std::pair<LWOOBJID, const char*> players[] = { { ALPHA, "Alpha" }, { BRAVO, "Bravo" }, { CHARLIE, "Charlie" } };
		uint16_t port = 3001;
		for (const auto& [id, name] : players) {
			ChatPackets::LoginSessionNotify notify;
			notify.playerID = id;
			notify.playerName = name;
			notify.zoneID = LWOZONEID(1000, 0, 0);
			notify.resync = true;
			Game::playerContainer.InsertPlayer(notify, WorldAt(port++));
		}
	}

	void TearDown() override {
		for (auto* team : TeamContainer::GetTeamsMut()) delete team;
		TeamContainer::GetTeamsMut().clear();
		Game::playerContainer.SetRetiring(true);
		Game::playerContainer.Shutdown();
		Game::playerContainer.SetRetiring(false);
		TearDownDependencies();
	}

	// An invite team of the players, the first leading
	TeamData* MakeTeam(const std::vector<LWOOBJID>& members, const bool local = false) {
		auto* team = new TeamData();
		team->teamID = 0x2000000000000001LL;
		team->leaderID = members.front();
		team->memberIDs = members;
		team->local = local;
		TeamContainer::GetTeamsMut().push_back(team);
		return team;
	}

	Sent Entered(const LWOOBJID player) {
		ChatPackets::ActivityWorldEntered entered;
		entered.playerID = player;
		return Read(PacketTestUtils::Capture([&] { TeamContainer::HandleActivityWorldEntered(entered, WorldAt(3002)); }));
	}
};

// As the one capture: a member went into the activity world; the others got the disband, caused by them, with no
// leader and no leaving, and no new leader first
TEST_F(ChatTeamsTests, AMemberEnteringAnActivityWorldDisbandsTheTeamForEveryMember) {
	MakeTeam({ ALPHA, BRAVO, CHARLIE });
	const auto sent = Entered(BRAVO);

	ASSERT_EQ(sent.removes.size(), 3u);
	EXPECT_EQ(sent.removeTargets, (std::vector<LWOOBJID>{ ALPHA, BRAVO, CHARLIE }));
	for (const auto& remove : sent.removes) {
		EXPECT_TRUE(remove.bDisband);
		EXPECT_FALSE(remove.bIsKicked);
		EXPECT_FALSE(remove.bIsLeaving);
		EXPECT_FALSE(remove.bLocal);
		EXPECT_EQ(remove.i64LeaderID, LWOOBJID_EMPTY);
		EXPECT_EQ(remove.i64PlayerID, BRAVO);
		EXPECT_EQ(remove.wsPlayerName, u"Bravo");
	}
	EXPECT_TRUE(sent.setLeaderTargets.empty());

	// Everyone's team is gone, and the worlds are told so
	for (const auto id : { ALPHA, BRAVO, CHARLIE }) EXPECT_EQ(TeamContainer::GetTeam(id), nullptr);
	ASSERT_EQ(sent.updates.size(), 1u);
	EXPECT_TRUE(sent.updates[0].deleteTeam);
}

TEST_F(ChatTeamsTests, ThePlayerWhoEntersNeedNotBeTheLeader) {
	MakeTeam({ ALPHA, BRAVO });
	const auto sent = Entered(ALPHA);
	ASSERT_EQ(sent.removes.size(), 2u);
	EXPECT_EQ(sent.removes[0].i64PlayerID, ALPHA);
	EXPECT_EQ(TeamContainer::GetTeam(BRAVO), nullptr);
}

TEST_F(ChatTeamsTests, APlayerOnNoTeamSendsNothing) {
	MakeTeam({ ALPHA, BRAVO });
	const auto sent = Entered(CHARLIE);
	EXPECT_TRUE(sent.removes.empty());
	EXPECT_TRUE(sent.updates.empty());
	EXPECT_NE(TeamContainer::GetTeam(ALPHA), nullptr);
}

TEST_F(ChatTeamsTests, ALocalTeamStays) {
	MakeTeam({ ALPHA, BRAVO }, true);
	const auto sent = Entered(ALPHA);
	EXPECT_TRUE(sent.removes.empty());
	EXPECT_NE(TeamContainer::GetTeam(BRAVO), nullptr);
}

// A team that breaks up some other way keeps its leader messages (only entering an activity world leaves them out)
TEST_F(ChatTeamsTests, ADisbandOtherwiseStillSendsTheLeaderFirst) {
	auto* team = MakeTeam({ ALPHA, BRAVO });
	const auto sent = Read(PacketTestUtils::Capture([&] { TeamContainer::DisbandTeam(team, BRAVO, u"Bravo"); }));
	ASSERT_EQ(sent.removes.size(), 2u);
	EXPECT_EQ(sent.setLeaderTargets, (std::vector<LWOOBJID>{ ALPHA, BRAVO }));
	EXPECT_EQ(sent.removes[0].i64LeaderID, ALPHA);
}

// Changing worlds: the world they left says they disconnected after the new one added them; they stay online
TEST_F(ChatTeamsTests, ADisconnectFromAWorldTheyLeftKeepsThePlayer) {
	ChatPackets::UnexpectedDisconnect notify;
	notify.playerID = ALPHA;
	Game::playerContainer.ScheduleRemovePlayer(notify, WorldAt(3009));
	Game::playerContainer.Update(25.0f);
	EXPECT_TRUE(static_cast<bool>(Game::playerContainer.GetPlayerData(ALPHA)));
}

// The world they are in lost them: they go offline after the wait
TEST_F(ChatTeamsTests, ADisconnectFromTheirWorldRemovesThePlayer) {
	ChatPackets::UnexpectedDisconnect notify;
	notify.playerID = ALPHA;
	Game::playerContainer.ScheduleRemovePlayer(notify, WorldAt(3001));
	Game::playerContainer.Update(10.0f);
	EXPECT_TRUE(static_cast<bool>(Game::playerContainer.GetPlayerData(ALPHA)));
	Game::playerContainer.Update(15.0f);
	EXPECT_FALSE(static_cast<bool>(Game::playerContainer.GetPlayerData(ALPHA)));
}

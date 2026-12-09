// The minigame's teams on the zone control object: the bookkeeping, and the MiniGameUpdateClient updates that give the
// client the same teams (LWOMinigameComponent keeps its teams only from those)
#include "GameDependencies.h"

#include "ActivityMessages.h"
#include "CDClientDatabase.h"
#include "Entity.h"
#include "EntityManager.h"
#include "MiniGameControlComponent.h"
#include "dGameMessagesTests/GameMessageTestUtils.h"
#include "eMiniGameUpdate.h"

#include <gtest/gtest.h>

#include <cstring>
#include <optional>

using namespace GameMessageTestUtils;

namespace {
	// What the client's msgMiniGameUpdateClient makes of an update: its type when the size is the one the client
	// applies it at, else nothing (the client drops it)
	std::optional<eMiniGameUpdate> ClientAccepts(const std::string& data) {
		if (data.size() < 4) return std::nullopt;
		uint32_t type{};
		std::memcpy(&type, data.data(), 4);
		constexpr uint32_t sizes[] = { 0x18, 0x10, 0x14, 0x10, 4, 12, 12, 12, 0x30, 0x34 };
		if (type >= std::size(sizes) || data.size() != sizes[type]) return std::nullopt;
		return static_cast<eMiniGameUpdate>(type);
	}

	uint32_t U32At(const std::string& data, const size_t offset) {
		uint32_t value{};
		std::memcpy(&value, data.data() + offset, 4);
		return value;
	}

	LWOOBJID IdAt(const std::string& data, const size_t offset) {
		LWOOBJID value{};
		std::memcpy(&value, data.data() + offset, 8);
		return value;
	}
}

class MiniGameControlComponentTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID zoneControlID = 0x3FFF'FFFFFFFELL;
	static constexpr LWOOBJID alice = 0x1000000000000101LL;
	static constexpr LWOOBJID bob = 0x1000000000000102LL;
	static constexpr LWOOBJID carol = 0x1000000000000103LL;

	Entity* zone{};
	MiniGameControlComponent* minigame{};

	void SetUp() override {
		SetUpDependencies();
		CDClientDatabase::Connect(":memory:");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS ComponentsRegistry (id INTEGER, component_type INTEGER, component_id INTEGER);");
		CDClientDatabase::ExecuteDML("CREATE TABLE IF NOT EXISTS Objects (id INTEGER, name TEXT, type TEXT, interactionDistance REAL);");
		zone = Game::entityManager->CreateEntity(info, nullptr, nullptr, true, zoneControlID);
		ASSERT_EQ(Game::entityManager->GetZoneControlEntity(), zone);
		minigame = zone->AddComponent<MiniGameControlComponent>(0);
		Mock().ClearSentPackets();
	}

	void TearDown() override {
		TearDownDependencies();
	}

	dServerMock& Mock() { return *static_cast<dServerMock*>(Game::server); }

	std::vector<GameMessages::MiniGameUpdateClient> Updates() {
		return SentGameMessages<GameMessages::MiniGameUpdateClient>(Mock().GetSentPackets());
	}
};

// Every update is the size the client applies it at, with its values where the client reads them
TEST_F(MiniGameControlComponentTests, UpdatesAreWhatTheClientReads) {
	using Update = GameMessages::MiniGameUpdateClient;
	EXPECT_EQ(ClientAccepts(Update::TeamSkills({ 1, 2, 3, 4, 5 })), eMiniGameUpdate::TEAM_SKILLS);
	EXPECT_EQ(ClientAccepts(Update::TeamScore(1, 2, 3.0f)), eMiniGameUpdate::TEAM_SCORE);
	EXPECT_EQ(ClientAccepts(Update::PlayerScore(alice, 2, 3.0f)), eMiniGameUpdate::PLAYER_SCORE);
	EXPECT_EQ(ClientAccepts(Update::PlayerTeam(alice, 2)), eMiniGameUpdate::PLAYER_TEAM);
	EXPECT_EQ(ClientAccepts(Update::SwapTeams()), eMiniGameUpdate::SWAP_TEAMS);
	EXPECT_EQ(ClientAccepts(Update::RemovePlayer(alice)), eMiniGameUpdate::REMOVE_PLAYER);
	EXPECT_EQ(ClientAccepts(Update::TeamColor(1, 7)), eMiniGameUpdate::TEAM_COLOR);
	EXPECT_EQ(ClientAccepts(Update::Parameters(2, 4)), eMiniGameUpdate::PARAMETERS);
	EXPECT_EQ(ClientAccepts(Update::TeamScores(1, {})), eMiniGameUpdate::TEAM_SCORES);
	EXPECT_EQ(ClientAccepts(Update::PlayerScores(alice, {})), eMiniGameUpdate::PLAYER_SCORES);

	const auto team = Update::PlayerTeam(alice, 2);
	EXPECT_EQ(IdAt(team, 4), alice);
	EXPECT_EQ(U32At(team, 12), 2u);
	const auto score = Update::PlayerScore(alice, 3, 1.5f);
	float value{};
	std::memcpy(&value, score.data() + 16, 4);
	EXPECT_EQ(U32At(score, 12), 3u);
	EXPECT_EQ(value, 1.5f);
	const auto scores = Update::TeamScores(4, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 2.0f });
	std::memcpy(&value, scores.data() + 8 + 9 * 4, 4);
	EXPECT_EQ(U32At(scores, 4), 4u);
	EXPECT_EQ(value, 2.0f);
}

// The message: a u32 byte count, then the bytes (the client's MiniGameUpdateClient::Deserialize)
TEST_F(MiniGameControlComponentTests, MessageIsTheByteCountThenTheData) {
	GameMessages::MiniGameUpdateClient update;
	update.target = zoneControlID;
	update.data = GameMessages::MiniGameUpdateClient::PlayerTeam(0x1000000000000002LL, 2);
	RakNet::BitStream payload;
	update.Serialize(payload);
	EXPECT_EQ(FromBitStream(payload).bytes, FromHex("10000000" "03000000" "0200000000000010" "02000000").bytes);
	const auto back = RoundTrip(update);
	EXPECT_EQ(back.data, update.data);
	ExpectTruncatedFails(update);
}

TEST_F(MiniGameControlComponentTests, TeamsStartEmptyAndParametersMakeThem) {
	EXPECT_EQ(minigame->GetNumTeams(), 0u);
	EXPECT_EQ(minigame->SetPlayerTeam(alice, 1), 0u);
	minigame->SetParameters(2, 3);
	EXPECT_EQ(minigame->GetNumTeams(), 2u);
	EXPECT_EQ(minigame->GetPlayersPerTeam(), 3u);
	const auto updates = Updates();
	ASSERT_EQ(updates.size(), 1u);
	EXPECT_EQ(updates[0].target, zoneControlID);
	EXPECT_TRUE(Mock().GetSentPackets()[0].broadcast);
	EXPECT_EQ(updates[0].data, GameMessages::MiniGameUpdateClient::Parameters(2, 3));
}

TEST_F(MiniGameControlComponentTests, PlayersJoinLeaveAndMove) {
	minigame->SetParameters(2, 2);
	Mock().ClearSentPackets();

	EXPECT_EQ(minigame->SetPlayerTeam(alice, 2), 2u);
	EXPECT_EQ(minigame->GetPlayerTeam(alice), 2u);
	EXPECT_EQ(minigame->GetTeamPlayers(2), std::vector<LWOOBJID>{ alice });
	// Already there: nothing to tell
	EXPECT_EQ(minigame->SetPlayerTeam(alice, 2), 2u);
	// A team that doesn't exist
	EXPECT_EQ(minigame->SetPlayerTeam(alice, 3), 0u);
	EXPECT_EQ(minigame->GetPlayerTeam(alice), 2u);
	// Moving: out, then in
	EXPECT_EQ(minigame->SetPlayerTeam(alice, 1), 1u);
	EXPECT_EQ(minigame->GetPlayerTeam(alice), 1u);
	EXPECT_TRUE(minigame->GetTeamPlayers(2).empty());
	EXPECT_TRUE(minigame->RemovePlayer(alice));
	EXPECT_FALSE(minigame->RemovePlayer(alice));
	EXPECT_EQ(minigame->GetPlayerTeam(alice), 0u);

	const auto updates = Updates();
	ASSERT_EQ(updates.size(), 4u);
	EXPECT_EQ(updates[0].data, GameMessages::MiniGameUpdateClient::PlayerTeam(alice, 2));
	EXPECT_EQ(updates[1].data, GameMessages::MiniGameUpdateClient::RemovePlayer(alice));
	EXPECT_EQ(updates[2].data, GameMessages::MiniGameUpdateClient::PlayerTeam(alice, 1));
	EXPECT_EQ(updates[3].data, GameMessages::MiniGameUpdateClient::RemovePlayer(alice));
	for (const auto& packet : Mock().GetSentPackets()) EXPECT_TRUE(packet.broadcast);
}

// A full team takes nobody; the player stays where it was
TEST_F(MiniGameControlComponentTests, AFullTeamRefuses) {
	minigame->SetParameters(2, 1);
	EXPECT_EQ(minigame->SetPlayerTeam(alice, 1), 1u);
	EXPECT_EQ(minigame->SetPlayerTeam(bob, 2), 2u);
	Mock().ClearSentPackets();
	EXPECT_EQ(minigame->SetPlayerTeam(bob, 1), 0u);
	EXPECT_EQ(minigame->GetPlayerTeam(bob), 2u);
	EXPECT_EQ(minigame->SetPlayerTeam(carol), 0u);
	EXPECT_TRUE(Updates().empty());
}

// Team 0: the first empty team, else the one with the fewest players that has room (the client's choice)
TEST_F(MiniGameControlComponentTests, TeamZeroPicksAsTheClient) {
	minigame->SetParameters(3, 2);
	EXPECT_EQ(minigame->SetPlayerTeam(alice, 2), 2u);
	EXPECT_EQ(minigame->SetPlayerTeam(bob), 1u);
	EXPECT_EQ(minigame->SetPlayerTeam(carol), 3u);
	minigame->RemovePlayer(bob);
	EXPECT_EQ(minigame->SetPlayerTeam(bob), 1u);
	// The update names the team picked, never 0 (the client takes a player out for a move to team 0)
	const auto updates = Updates();
	EXPECT_EQ(updates.back().data, GameMessages::MiniGameUpdateClient::PlayerTeam(bob, 1));
}

TEST_F(MiniGameControlComponentTests, NewParametersEmptyTheTeams) {
	minigame->SetParameters(2, 2);
	minigame->SetPlayerTeam(alice, 1);
	minigame->SetTeamColor(1, 5);
	minigame->SetParameters(2, 2);
	EXPECT_EQ(minigame->GetPlayerTeam(alice), 0u);
	EXPECT_EQ(minigame->GetTeamColor(1), 0);
}

// A player loading in later gets the whole state, to its client only: the parameters, the colors, every player's team
TEST_F(MiniGameControlComponentTests, LateJoinerGetsTheTeams) {
	minigame->OnPlayerLoaded(ClientAddress());
	EXPECT_TRUE(Mock().GetSentPackets().empty());

	minigame->SetParameters(2, 2);
	minigame->SetTeamColor(2, 9);
	minigame->SetPlayerTeam(alice, 1);
	minigame->SetPlayerTeam(bob, 2);
	Mock().ClearSentPackets();

	minigame->OnPlayerLoaded(ClientAddress());
	const auto updates = Updates();
	ASSERT_EQ(updates.size(), 4u);
	EXPECT_EQ(updates[0].data, GameMessages::MiniGameUpdateClient::Parameters(2, 2));
	EXPECT_EQ(updates[1].data, GameMessages::MiniGameUpdateClient::PlayerTeam(alice, 1));
	EXPECT_EQ(updates[2].data, GameMessages::MiniGameUpdateClient::TeamColor(2, 9));
	EXPECT_EQ(updates[3].data, GameMessages::MiniGameUpdateClient::PlayerTeam(bob, 2));
	for (const auto& packet : Mock().GetSentPackets()) {
		EXPECT_FALSE(packet.broadcast);
		EXPECT_EQ(packet.sysAddr, ClientAddress());
	}
	for (const auto& update : updates) EXPECT_EQ(update.target, zoneControlID);
}

// Leaving the zone takes the player out of its team, and everyone hears it
TEST_F(MiniGameControlComponentTests, LeavingTheZoneLeavesTheTeam) {
	minigame->SetParameters(2, 2);
	minigame->SetPlayerTeam(alice, 1);
	Mock().ClearSentPackets();
	minigame->OnPlayerRemoved(alice);
	EXPECT_EQ(minigame->GetPlayerTeam(alice), 0u);
	const auto updates = Updates();
	ASSERT_EQ(updates.size(), 1u);
	EXPECT_EQ(updates[0].data, GameMessages::MiniGameUpdateClient::RemovePlayer(alice));
	Mock().ClearSentPackets();
	minigame->OnPlayerRemoved(carol);
	EXPECT_TRUE(Mock().GetSentPackets().empty());
}

TEST_F(MiniGameControlComponentTests, ZoneTeamIsTheZoneControlObjects) {
	minigame->SetParameters(2, 2);
	minigame->SetPlayerTeam(bob, 2);
	EXPECT_EQ(MiniGameControlComponent::GetZoneTeam(bob), 2u);
	EXPECT_EQ(MiniGameControlComponent::GetZoneTeam(alice), 0u);
}

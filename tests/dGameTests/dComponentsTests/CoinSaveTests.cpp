// The player's coins: the cc attribute of <char> a save writes (pinned byte for byte with its neighbours), what a coin
// change tells the client (SetCurrency, pinned with live bytes), the economy ledger and the CurrencyCollected
// statistic, and that coins are in no construction. Only the load, the save and the two coin helpers below are used,
// so the pins hold whichever object keeps the coins.
#include "GameDependencies.h"

#include "CDClientDatabase.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "EconomyLedger.h"
#include "Entity.h"
#include "EntityManager.h"
#include "PlayerMessages.h"
#include "User.h"
#include "dServer.h"
#include "eLootSourceType.h"
#include "tinyxml2.h"

#include "dGameMessagesTests/GameMessageTestUtils.h"

#include <gtest/gtest.h>
#include <regex>
#include <string>
#include <vector>

using namespace GameMessageTestUtils;

namespace {
	// The play time and the vote day change with the clock: their values are left out of the pins
	std::string Normalize(const std::string& xml) {
		static const std::regex clock(R"#( (time|stime|vd)="[0-9]+")#");
		return std::regex_replace(xml, clock, " $1=\"*\"");
	}

	// The economy ledger's coin rows, as a flush writes them
	class LedgerDatabase : public TestSQLDatabase {
	public:
		std::vector<IEconomyLedger::CurrencyFlow> currency;
		std::string xml;
		std::optional<CharacterXml> ClaimCharacterXml(const LWOOBJID) override { return CharacterXml{ xml, 1 }; }
		void RecordEconomy(const std::vector<CurrencyFlow>& flows, const std::vector<UScoreFlow>&, const std::vector<ItemFlow>&,
			const std::vector<ItemTransfer>&, const std::vector<MapEvent>&, const std::vector<PlayerStat>&) override {
			currency.insert(currency.end(), flows.begin(), flows.end());
		}
	};

	constexpr const char* Stats = "0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;";
}

class CoinSaveTests : public GameDependenciesTest {
protected:
	static constexpr LWOOBJID PLAYER = 0x1000000000000001LL;
	static constexpr LWOOBJID OTHER = 0x0102030405060708LL;

	std::unique_ptr<User> user;
	std::unique_ptr<Character> character;
	std::unique_ptr<Entity> player;
	LedgerDatabase* ledger{};

	void SetUp() override {
		SetUpDependencies();
		ledger = new LedgerDatabase();
		Database::_setDatabase(ledger); // managed by the Database
		EconomyLedger::Flush(); // anything an earlier test left
		ledger->currency.clear();
		Game::zoneManager->LoadZone(LWOZONEID(1800, 2, 0));
		static_cast<dServerMock*>(Game::server)->SetZoneId(1800);
		CDClientDatabase::Connect(":memory:");
	}

	void TearDown() override {
		Unload();
		EconomyLedger::Flush();
		TearDownDependencies();
	}

	void Unload() {
		if (player) {
			Game::entityManager->_removeEntity(player->GetObjectID());
			player->SetCharacter(nullptr);
		}
		player.reset();
		character.reset();
		user.reset();
	}

	// A player loaded from this save as a world loads one: the character record (its xml from the database), then
	// each component's save data
	void Load(const std::string& xml) {
		Unload();
		user = std::make_unique<User>(ClientAddress(), "tester", "key");
		ledger->xml = xml;
		character = std::make_unique<Character>(1, user.get());
		character->UpdateFromDatabase();
		auto playerInfo = info;
		playerInfo.lot = 1;
		player = std::make_unique<Entity>(PLAYER, playerInfo);
		player->SetCharacter(character.get());
		character->SetEntity(player.get());
		auto* const characterComponent = player->AddComponent<CharacterComponent>(-1, character.get(), ClientAddress());
		characterComponent->LoadFromSaveData(character->GetXMLDoc());
		Game::entityManager->_addEntity(player.get());
		static_cast<dServerMock*>(Game::server)->ClearSentPackets();
	}

	std::string Save() {
		character->SaveXMLToDatabase();
		return Normalize(character->GetXMLData());
	}

	// The two places a coin change goes through
	int64_t Coins() const { return player->GetComponent<CharacterComponent>()->GetCoins(); }
	void SetCoins(const int64_t coins, const eLootSourceType source, const CoinSource& coinSource = {}) { player->GetComponent<CharacterComponent>()->SetCoins(coins, source, coinSource); }

	std::vector<PacketBytes> SentSetCurrency() const {
		std::vector<PacketBytes> sent;
		for (const auto& packet : static_cast<dServerMock*>(Game::server)->GetSentPackets()) {
			RakNet::BitStream bitStream(const_cast<unsigned char*>(packet.bytes.data()), packet.bytes.size(), false);
			LWOOBJID target{};
			MessageType::Game msgId{};
			if (!GameMessages::NetGameMsg::ReadPacketHeader(bitStream, target, msgId) || msgId != MessageType::Game::SET_CURRENCY) continue;
			EXPECT_EQ(packet.sysAddr, ClientAddress());
			EXPECT_FALSE(packet.broadcast);
			sent.push_back({ packet.bytes, packet.bits });
		}
		return sent;
	}

	std::vector<IEconomyLedger::CurrencyFlow> Ledger() {
		EconomyLedger::Flush();
		auto flows = ledger->currency;
		ledger->currency.clear();
		return flows;
	}

	// The first of the statistics
	uint64_t CurrencyCollected() const {
		const auto stats = player->GetComponent<CharacterComponent>()->StatisticsToString();
		return std::stoull(stats.substr(0, stats.find(';')));
	}
};

namespace {
	// A save in the usual layout (as character creation and the saves after it write it)
	const std::string Usual = std::string(R"(<obj v="1"><mf hc="1" hs="2" t="3" l="4" lh="5" rh="6" es="7" ess="8" ms="9"/>)") +
		R"(<char acct="1" cc="10" gm="0" ls="0" lzx="1" lzy="2" lzz="3" lzrx="0" lzry="0" lzrz="0" lzrw="1" stt=")" + Stats + R"(">)" +
		R"(<vl><l id="1000" cid="0"/></vl><ue/><zs/></char><flag/><res/></obj>)";
}

// The coins are read from cc
TEST_F(CoinSaveTests, CoinsAreRead) {
	Load(Usual);
	EXPECT_EQ(Coins(), 10);
	Load(R"(<obj v="1"><mf/><char cc="9223372036854775807"/></obj>)");
	EXPECT_EQ(Coins(), INT64_MAX);
	Load(R"(<obj v="1"><mf/><char cc="-5"/></obj>)");
	EXPECT_EQ(Coins(), -5);
	// Not a number, or missing: none (the client reads both as 0 too)
	Load(R"(<obj v="1"><mf/><char cc="abc"/></obj>)");
	EXPECT_EQ(Coins(), 0);
	Load(R"(<obj v="1"><mf/><char/></obj>)");
	EXPECT_EQ(Coins(), 0);
}

// Changed coins are written to cc in place; nothing around it moves
TEST_F(CoinSaveTests, ChangedCoinsAreSavedInPlace) {
	Load(Usual);
	SetCoins(1234567890123, eLootSourceType::MODERATION);
	const auto saved = Save();
	EXPECT_EQ(saved, R"(<obj v="1"><mf hc="1" hs="2" t="3" l="4" lh="5" rh="6" es="7" ess="8" ms="9"/><char acct="1" cc="1234567890123" gm="0" ls="0" lzx="1" lzy="2" lzz="3" lzrx="0" lzry="0" lzrz="0" lzrw="1" stt="1234567890113;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" lrid="0" time="*" stime="*"><vl><l id="1000" cid="0"/></vl><ue/><zs/></char><flag/><res/></obj>)") << saved;

	// Loading what was saved gives the same coins and the same save
	Load(saved);
	EXPECT_EQ(Coins(), 1234567890123);
	EXPECT_EQ(Save(), saved);
}

// An unchanged save keeps its coins, also odd ones
TEST_F(CoinSaveTests, UnchangedCoinsAreWrittenBack) {
	Load(R"(<obj v="1"><mf/><char cc="-5" gm="0"/></obj>)");
	EXPECT_EQ(Save(), R"(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char cc="-5" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><res/></obj>)");
	Load(R"(<obj v="1"><mf/><char cc="9223372036854775807" gm="0"/></obj>)");
	EXPECT_NE(Save().find(R"(<char cc="9223372036854775807" gm="0" )"), std::string::npos);
}

// A save without cc gains it right after gm
TEST_F(CoinSaveTests, SaveWithoutCoins) {
	Load(R"(<obj v="1"><mf/><char acct="1"/></obj>)");
	SetCoins(25, eLootSourceType::MODERATION);
	const auto saved = Save();
	EXPECT_EQ(saved, R"(<obj v="1"><mf es="33" ess="1" hc="0" hs="0" l="1" lh="23571472" ms="8" rh="23124164" t="0"/><char acct="1" gm="0" cc="25" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene="" ls="0" ttip="0" cm="9223372036854775807" edit="0" mldt="0" gid="0" gn="" v="3" vd="*" rpt="0" stt="25;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;0;" lrid="0" time="*" stime="*"><ue/><vl/><zs/></char><flag/><res/></obj>)") << saved;

	// cc that was not a number is written as the coins the player has
	Load(R"(<obj v="1"><mf/><char cc="abc" gm="0"/></obj>)");
	EXPECT_NE(Save().find(R"(<char cc="0" gm="0" )"), std::string::npos);
}

// A save without <mf> still saves the coins
TEST_F(CoinSaveTests, SaveWithoutTheMinifig) {
	Load(R"(<obj v="1"><char cc="3"/></obj>)");
	SetCoins(40, eLootSourceType::MODERATION);
	const auto saved = Save();
	EXPECT_EQ(saved, R"(<obj v="1"><char cc="40" gm="0" lzid="132872" lzcs="0" lnzid="0" lwid="1800" tscene=""><ue/></char><flag/><res/></obj>)") << saved;
}

// A coin change sends the player's client SetCurrency with the new total and its source, as live did (the bytes are
// the live captures of SetCurrencySourceTests)
TEST_F(CoinSaveTests, ACoinChangeTellsTheClient) {
	Load(Usual);
	SetCoins(253493, eLootSourceType::PICKUP, CoinSource::Position(NiPoint3(-142.26820373535156f, 69.87815856933594f, 391.2568359375f)));
	SetCoins(206082, eLootSourceType::MISSION, CoinSource::Object(*player));
	SetCoins(222772, eLootSourceType::TRADE, CoinSource::Trade(OTHER));
	SetCoins(22881, eLootSourceType::DELETION);
	const auto sent = SentSetCurrency();
	ASSERT_EQ(sent.size(), 4u);
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 85 00 35 de 03 00 00 00 00 00 54 a2 07 61 cf 60 c5 a1 70 50 61 a1 88 58 00 00 00", 341), sent[0]);
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 85 00 02 25 03 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 40 40 00 00 20 20 00 00 00 00 00 02 08 10 00 00 00", 437), sent[1]);
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 85 00 34 66 03 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 10 80 70 60 50 40 30 20 18 30 00 00 00", 405), sent[2]);
	EXPECT_PACKET_EQ(FromHex("53 05 00 0c 00 00 00 00 01 00 00 00 00 00 00 10 85 00 61 59 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 08 40 00 00 00", 341), sent[3]);
	EXPECT_EQ(Coins(), 22881);
}

// Coins never go below 0: what would be negative is 0, and the client is told 0
TEST_F(CoinSaveTests, CoinsDoNotGoNegative) {
	Load(Usual);
	SetCoins(-100, eLootSourceType::MODERATION);
	EXPECT_EQ(Coins(), 0);
	const auto sent = SentSetCurrency();
	ASSERT_EQ(sent.size(), 1u);
	GameMessages::SetCurrency expected;
	expected.target = PLAYER;
	expected.currency = 0;
	expected.sourceType = eLootSourceType::MODERATION;
	EXPECT_PACKET_EQ(StructPacket(expected), sent[0]);
	EXPECT_NE(Save().find(R"( cc="0" )"), std::string::npos);
}

// The ledger records what was gained and spent per source; a gain adds to CurrencyCollected, a loss does not
TEST_F(CoinSaveTests, LedgerAndCurrencyCollected) {
	Load(Usual);
	player->GetComponent<CharacterComponent>()->InitializeStatisticsFromString(Stats);
	SetCoins(110, eLootSourceType::PICKUP);
	SetCoins(60, eLootSourceType::VENDOR);
	SetCoins(60, eLootSourceType::VENDOR);
	const auto flows = Ledger();
	ASSERT_EQ(flows.size(), 2u);
	for (const auto& flow : flows) {
		EXPECT_EQ(flow.characterId, 1);
		if (flow.source == static_cast<uint32_t>(eLootSourceType::PICKUP)) {
			EXPECT_EQ(flow.gained, 100);
			EXPECT_EQ(flow.spent, 0);
		} else {
			EXPECT_EQ(flow.source, static_cast<uint32_t>(eLootSourceType::VENDOR));
			EXPECT_EQ(flow.gained, 0);
			EXPECT_EQ(flow.spent, 50);
		}
	}
	EXPECT_EQ(CurrencyCollected(), 100u);
}

// Coins are not in the character component's construction (the client has them from the save and
// SetCurrency only)
TEST_F(CoinSaveTests, CoinsAreInNoConstruction) {
	Load(Usual);
	auto* const characterComponent = player->GetComponent<CharacterComponent>();
	RakNet::BitStream before;
	characterComponent->Serialize(before, true);
	// (a loss: a gain adds to CurrencyCollected, which is in the construction)
	SetCoins(3, eLootSourceType::MODERATION);
	ASSERT_EQ(Coins(), 3);
	RakNet::BitStream after;
	characterComponent->Serialize(after, true);
	EXPECT_PACKET_EQ(FromBitStream(before), FromBitStream(after));
}

// The most coins the player can hold is cm, the largest int64 without it; a save keeps the one it has
TEST_F(CoinSaveTests, MaxCoinsAreRead) {
	Load(Usual);
	EXPECT_EQ(player->GetComponent<CharacterComponent>()->GetMaxCoins(), INT64_MAX);
	EXPECT_NE(Save().find(R"( cm="9223372036854775807" )"), std::string::npos);

	Load(R"(<obj v="1"><mf/><char cc="10" cm="5000" gm="0"/></obj>)");
	EXPECT_EQ(player->GetComponent<CharacterComponent>()->GetMaxCoins(), 5000);
	const auto saved = Save();
	EXPECT_NE(saved.find(R"(<char cc="10" cm="5000" gm="0" )"), std::string::npos) << saved;
	Load(saved);
	EXPECT_EQ(player->GetComponent<CharacterComponent>()->GetMaxCoins(), 5000);
	EXPECT_NE(Save().find(R"(<char cc="10" cm="5000" gm="0" )"), std::string::npos);

	// Coins above it stay as they are until they change (the client loads them the same way)
	Load(R"(<obj v="1"><mf/><char cc="22609" cm="5000" gm="0"/></obj>)");
	EXPECT_EQ(Coins(), 22609);
	EXPECT_NE(Save().find(R"(<char cc="22609" cm="5000" )"), std::string::npos);
}

// Coins can be gained up to the most the player can hold: a gain that ends there is kept whole
TEST_F(CoinSaveTests, GainUpToTheMax) {
	Load(R"(<obj v="1"><mf/><char cc="90" cm="100" gm="0"/></obj>)");
	player->GetComponent<CharacterComponent>()->InitializeStatisticsFromString(Stats);
	SetCoins(100, eLootSourceType::PICKUP);
	EXPECT_EQ(Coins(), 100);
	EXPECT_EQ(CurrencyCollected(), 10u);
	const auto flows = Ledger();
	ASSERT_EQ(flows.size(), 1u);
	EXPECT_EQ(flows[0].gained, 10);
	EXPECT_NE(Save().find(R"( cc="100" cm="100" )"), std::string::npos);
}

// A gain past the most the player can hold keeps only what fits, as live did for a full wallet: the client is still
// told the coins asked for (a wallet at its most that picked up 3 was sent its most plus 3), the ledger and
// CurrencyCollected count what was kept
TEST_F(CoinSaveTests, GainOverTheMaxKeepsWhatFits) {
	Load(R"(<obj v="1"><mf/><char cc="98" cm="100" gm="0"/></obj>)");
	player->GetComponent<CharacterComponent>()->InitializeStatisticsFromString(Stats);
	SetCoins(103, eLootSourceType::PICKUP);
	EXPECT_EQ(Coins(), 100);
	EXPECT_EQ(CurrencyCollected(), 2u);
	// At the most already: nothing is kept or counted
	SetCoins(101, eLootSourceType::PICKUP);
	EXPECT_EQ(Coins(), 100);
	EXPECT_EQ(CurrencyCollected(), 2u);

	const auto sent = SentSetCurrency();
	ASSERT_EQ(sent.size(), 2u);
	GameMessages::SetCurrency expected;
	expected.target = PLAYER;
	expected.sourceType = eLootSourceType::PICKUP;
	expected.currency = 103;
	EXPECT_PACKET_EQ(StructPacket(expected), sent[0]);
	expected.currency = 101;
	EXPECT_PACKET_EQ(StructPacket(expected), sent[1]);

	const auto flows = Ledger();
	ASSERT_EQ(flows.size(), 1u);
	EXPECT_EQ(flows[0].gained, 2);
	EXPECT_EQ(flows[0].spent, 0);
	EXPECT_NE(Save().find(R"( cc="100" cm="100" )"), std::string::npos);
}

// Coins above the most the player can hold (a save that had them) are stopped at it by the next change, as the
// client stops them
TEST_F(CoinSaveTests, ChangeAboveTheMaxStopsAtIt) {
	Load(R"(<obj v="1"><mf/><char cc="22609" cm="5000" gm="0"/></obj>)");
	SetCoins(22509, eLootSourceType::VENDOR);
	EXPECT_EQ(Coins(), 5000);
	const auto flows = Ledger();
	ASSERT_EQ(flows.size(), 1u);
	EXPECT_EQ(flows[0].spent, 17609);
}

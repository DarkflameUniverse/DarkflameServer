#include <gtest/gtest.h>

#include <map>

#include "GameDependencies.h"
#include "TradeComponent.h"
#include "TradingManager.h"

namespace {
	const std::map<LWOOBJID, HeldTradeItem> g_Held = {
		{ 100, { 1727, 5 } },
		{ 200, { 3040, 1 } },
		{ 300, { 1727, 2, true, false } },
		{ 400, { 1727, 2, false, true } },
		{ 500, { 1727, 2, false, false, false, true } },
		{ 600, { 6662, 1, false, false, true, false } },
	};

	class TradeAcceptTest : public GameDependenciesTest {
	protected:
		void SetUp() override {
			SetUpDependencies();
		}

		void TearDown() override {
			TearDownDependencies();
		}
	};

	std::optional<HeldTradeItem> FindHeld(const LWOOBJID itemId) {
		const auto it = g_Held.find(itemId);
		if (it == g_Held.end()) return std::nullopt;
		return it->second;
	}
}

TEST(TradeOfferTest, AnOfferOfHeldItemsIsKept) {
	const std::vector<TradeItem> offered = { { 100, 1727, 3 }, { 200, 3040, 1 } };
	const auto resolved = TradeComponent::ResolveOffer(offered, FindHeld);
	ASSERT_TRUE(resolved.has_value());
	EXPECT_EQ(*resolved, offered);
}

TEST(TradeOfferTest, AnEmptyOfferIsKept) {
	const auto resolved = TradeComponent::ResolveOffer({}, FindHeld);
	ASSERT_TRUE(resolved.has_value());
	EXPECT_TRUE(resolved->empty());
}

TEST(TradeOfferTest, TheLotComesFromTheHeldItem) {
	const auto resolved = TradeComponent::ResolveOffer({ { 100, 7777, 2 } }, FindHeld);
	ASSERT_TRUE(resolved.has_value());
	ASSERT_EQ(resolved->size(), 1);
	EXPECT_EQ(resolved->front().itemLot, 1727);
	EXPECT_EQ(resolved->front().itemCount, 2);
}

TEST(TradeOfferTest, TheCountStopsAtTheHeldCount) {
	const auto resolved = TradeComponent::ResolveOffer({ { 100, 1727, 4000000000U } }, FindHeld);
	ASSERT_TRUE(resolved.has_value());
	ASSERT_EQ(resolved->size(), 1);
	EXPECT_EQ(resolved->front().itemCount, 5);
}

TEST(TradeOfferTest, AnItemOfferedTwiceIsRefused) {
	EXPECT_FALSE(TradeComponent::ResolveOffer({ { 100, 1727, 3 }, { 100, 1727, 3 } }, FindHeld).has_value());
}

TEST(TradeOfferTest, AnItemThePlayerDoesNotHoldIsRefused) {
	EXPECT_FALSE(TradeComponent::ResolveOffer({ { 900, 1727, 1 } }, FindHeld).has_value());
}

TEST(TradeOfferTest, ACountOfZeroIsRefused) {
	EXPECT_FALSE(TradeComponent::ResolveOffer({ { 100, 1727, 0 } }, FindHeld).has_value());
}

TEST(TradeOfferTest, ABoundItemIsRefused) {
	EXPECT_FALSE(TradeComponent::ResolveOffer({ { 300, 1727, 1 } }, FindHeld).has_value());
	EXPECT_FALSE(TradeComponent::ResolveOffer({ { 100, 1727, 1 }, { 300, 1727, 1 } }, FindHeld).has_value());
}

TEST(TradeOfferTest, AnEquippedItemIsRefused) {
	EXPECT_FALSE(TradeComponent::ResolveOffer({ { 400, 1727, 1 } }, FindHeld).has_value());
}

TEST(TradeOfferTest, AnItemThatMayNotBeDeletedIsRefused) {
	EXPECT_FALSE(TradeComponent::ResolveOffer({ { 500, 1727, 1 } }, FindHeld).has_value());
	EXPECT_FALSE(TradeComponent::ResolveOffer({ { 100, 1727, 1 }, { 500, 1727, 1 } }, FindHeld).has_value());
}

TEST(TradeOfferTest, AModelThatIsNotApprovedIsRefused) {
	EXPECT_FALSE(TradeComponent::ResolveOffer({ { 600, 6662, 1 } }, FindHeld).has_value());
	EXPECT_FALSE(TradeComponent::ResolveOffer({ { 100, 1727, 1 }, { 600, 6662, 1 } }, FindHeld).has_value());
}

TEST(TradeOfferTest, OnlyAnApprovedBrickBuiltModelIsApproved) {
	LwoNameValue config;
	// No moderation status
	EXPECT_FALSE(TradeComponent::IsApproved(TradeComponent::BrickBuiltModelLot, config));

	config.Insert<int32_t>(u"userModelMod", 0);
	EXPECT_FALSE(TradeComponent::IsApproved(TradeComponent::BrickBuiltModelLot, config));

	config.Insert<int32_t>(u"userModelMod", 2);
	EXPECT_FALSE(TradeComponent::IsApproved(TradeComponent::BrickBuiltModelLot, config));

	// Not a number
	config.Insert<bool>(u"userModelMod", true);
	EXPECT_FALSE(TradeComponent::IsApproved(TradeComponent::BrickBuiltModelLot, config));

	config.Insert<int32_t>(u"userModelMod", TradeComponent::ApprovedModerationStatus);
	EXPECT_TRUE(TradeComponent::IsApproved(TradeComponent::BrickBuiltModelLot, config));
}

TEST(TradeOfferTest, OnlyAPetWithAnApprovedNameOrNoNameIsTradable) {
	EXPECT_TRUE(TradeComponent::IsPetNameTradable(0)); // no name yet
	EXPECT_FALSE(TradeComponent::IsPetNameTradable(1)); // waiting for moderation
	EXPECT_TRUE(TradeComponent::IsPetNameTradable(2)); // approved
	EXPECT_FALSE(TradeComponent::IsPetNameTradable(3)); // rejected
	EXPECT_FALSE(TradeComponent::IsPetNameTradable(4)); // has to be renamed
	EXPECT_TRUE(TradeComponent::IsPetNameTradable(5));
	EXPECT_FALSE(TradeComponent::IsPetNameTradable(-1));
}

TEST(TradeOfferTest, AnItemThatIsNotAModelHasNoModerationStatus) {
	LwoNameValue config;
	EXPECT_TRUE(TradeComponent::IsApproved(1727, config));

	config.Insert<int32_t>(u"userModelMod", 0);
	EXPECT_TRUE(TradeComponent::IsApproved(1727, config));
}

TEST(TradeOfferTest, AnOfferFillsTheSlotsOfTheTradeWindowAtMost) {
	const auto findAny = [](const LWOOBJID) -> std::optional<HeldTradeItem> {
		return HeldTradeItem{ 1727, 1 };
	};

	std::vector<TradeItem> offered;
	for (LWOOBJID itemId = 1; itemId <= TradeComponent::MaxOfferedItems; itemId++) offered.push_back({ itemId, 1727, 1 });
	EXPECT_TRUE(TradeComponent::ResolveOffer(offered, findAny).has_value());

	offered.push_back({ TradeComponent::MaxOfferedItems + 1, 1727, 1 });
	EXPECT_FALSE(TradeComponent::ResolveOffer(offered, findAny).has_value());
}

TEST_F(TradeAcceptTest, OnlyTheFinalAcceptCounts) {
	Trade trade(1, 10, 20);
	EXPECT_FALSE(trade.GetAccepted(10));

	trade.SetAccepted(10, true);
	EXPECT_FALSE(trade.GetAccepted(10));

	trade.SetAccepted(10, false);
	EXPECT_TRUE(trade.GetAccepted(10));
	EXPECT_FALSE(trade.GetAccepted(20));
	// Not a participant
	EXPECT_FALSE(trade.GetAccepted(30));
}

TEST_F(TradeAcceptTest, AChangedOfferTakesBothAcceptsBack) {
	Trade trade(1, 10, 20);
	trade.SetAccepted(10, false);
	ASSERT_TRUE(trade.GetAccepted(10));

	// What the update handler does once the new offer is stored
	trade.SetItems(20, { { 100, 1727, 1 } });
	trade.ResetAccepted();
	EXPECT_FALSE(trade.GetAccepted(10));
	EXPECT_FALSE(trade.GetAccepted(20));

	// The other player's accept alone does not complete the trade, both have to accept again
	trade.SetAccepted(20, false);
	EXPECT_TRUE(trade.GetAccepted(20));
	EXPECT_FALSE(trade.GetAccepted(10));
}

// The requester hears what became of a trade request (ServerTradeInitialReply)
TEST_F(TradeAcceptTest, ATradeRequestIsAnsweredAsLiveAnsweredIt) {
	EXPECT_EQ(TradeComponent::InviteResult(false, LWOOBJID_EMPTY, 10), eTradeInviteResult::NOT_FOUND);
	EXPECT_EQ(TradeComponent::InviteResult(true, LWOOBJID_EMPTY, 10), eTradeInviteResult::INVITE_SENT);

	// Accepting an invitation is a request to the player who sent it, who is in a trade with the requester
	EXPECT_EQ(TradeComponent::InviteResult(true, 10, 10), eTradeInviteResult::INVITE_SENT);

	// An invitee in a trade with someone else stays in it
	EXPECT_EQ(TradeComponent::InviteResult(true, 30, 10), eTradeInviteResult::ALREADY_TRADING);
}

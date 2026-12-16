#include <gtest/gtest.h>

#include "HotPropertySlots.h"
#include "PropertyRentRules.h"

using namespace PropertyRentRules;

// Each kind of PropertyTemplate row in the data (minimumPrice, rentDuration, durationType)
TEST(PropertyRentRulesTests, TemplateRates) {
	// Block Yard and the free AG small rows: 0 or 1 coin, forever
	EXPECT_EQ(TemplateRate(0, 1, 0), std::nullopt);
	EXPECT_EQ(TemplateRate(1, 1, 0), std::nullopt);
	// "Property1": forever, for the longest count
	EXPECT_EQ(TemplateRate(1, 2147483647, 0), std::nullopt);
	// Every property world and racing track: 1 calendar month
	EXPECT_EQ(TemplateRate(1000, 1, 6), (Rate{ 1000, 30 * DAY, 1 }));
	EXPECT_EQ(TemplateRate(500, 1, 6), (Rate{ 500, 30 * DAY, 1 }));
	// The test templates and new paths: 7 days
	EXPECT_EQ(TemplateRate(10000, 7, 1), (Rate{ 10000, 7 * DAY, 0 }));
	// The Headspaces: 29999 days
	EXPECT_EQ(TemplateRate(1, 29999, 1), (Rate{ 1, 29999 * DAY, 0 }));
	// No count or no price: free
	EXPECT_EQ(TemplateRate(500, 0, 6), std::nullopt);
	EXPECT_EQ(TemplateRate(-858993460, 98, 4), std::nullopt);
	// Units no data uses and nothing names (2-5, 7): 30-day months
	for (const int32_t unit : { 2, 3, 4, 5, 7 }) EXPECT_EQ(TemplateRate(100, 2, unit), (Rate{ 100, 60 * DAY, 0 })) << unit;
}

// A calendar month falls on the same day and time, or the last day of a shorter month
TEST(PropertyRentRulesTests, CalendarMonths) {
	// 2027-01-31 12:34:56 UTC
	constexpr int64_t jan31 = 1801398896;
	EXPECT_EQ(AddMonths(jan31, 1), jan31 + 28 * DAY);            // 2027-02-28
	EXPECT_EQ(AddMonths(jan31, 2), jan31 + (28 + 31) * DAY);     // 2027-03-31
	EXPECT_EQ(AddMonths(jan31, 12), jan31 + 365 * DAY);          // 2028-01-31
	EXPECT_EQ(AddMonths(jan31, 13), jan31 + (365 + 29) * DAY);   // 2028-02-29, a leap year
	// 2026-12-15 00:00:00 UTC: over the year's end
	constexpr int64_t dec15 = 1797292800;
	EXPECT_EQ(AddMonths(dec15, 1), dec15 + 31 * DAY);
	EXPECT_EQ(NextDue(Rate{ 1000, 30 * DAY, 1 }, jan31), jan31 + 28 * DAY);
	EXPECT_EQ(NextDue(Rate{ 1, 29999 * DAY, 0 }, jan31), jan31 + 29999 * DAY);
}

TEST(PropertyRentRulesTests, OverridesWin) {
	const auto month = TemplateRate(1000, 1, 6);
	EXPECT_EQ(Resolve(month, std::nullopt, std::nullopt), month);
	EXPECT_EQ(Resolve(month, 0, 0), std::nullopt);                          // made free
	EXPECT_EQ(Resolve(month, 250, 0), (Rate{ 250, 30 * DAY, 1 }));          // the template's period, a calendar month
	EXPECT_EQ(Resolve(month, 250, 7), (Rate{ 250, 7 * DAY, 0 }));
	EXPECT_EQ(Resolve(std::nullopt, 100, 0), (Rate{ 100, 30 * DAY, 0 }));   // a free world given a price
}

TEST(PropertyRentRulesTests, Charging) {
	const Rate rate{ 1000, 30 * DAY, 0 };
	const int64_t now = 1'800'000'000, grace = 3 * DAY;
	// Free and not yet due
	EXPECT_EQ(Decide(std::nullopt, 0, now, 0, grace).outcome, eOutcome::NOT_DUE);
	EXPECT_EQ(Decide(rate, now + 10, now, 5000, grace).outcome, eOutcome::NOT_DUE);
	// Never charged: due now; paying moves it one period on
	EXPECT_EQ(Decide(rate, 0, now, 5000, grace), (Decision{ eOutcome::PAID, 1000, now + 30 * DAY, false }));
	// Long overdue: only one period is charged, counted from now
	EXPECT_EQ(Decide(rate, now - 90 * DAY, now, 5000, grace), (Decision{ eOutcome::PAID, 1000, now + 30 * DAY, false }));
	// Can't pay: the grace period starts at the due date (now, when never charged)
	EXPECT_EQ(Decide(rate, 0, now, 999, grace), (Decision{ eOutcome::UNPAID, 0, now, false }));
	EXPECT_EQ(Decide(rate, now - DAY, now, 0, grace), (Decision{ eOutcome::UNPAID, 0, now - DAY, false }));
	EXPECT_EQ(Decide(rate, now - 3 * DAY, now, 0, grace), (Decision{ eOutcome::UNPAID, 0, now - 3 * DAY, true }));
	EXPECT_TRUE(Decide(rate, 0, now, 0, 0).overdue);
	// A calendar month is paid up to the same day next month
	EXPECT_EQ(Decide(Rate{ 1000, 30 * DAY, 1 }, 0, now, 5000, grace), (Decision{ eOutcome::PAID, 1000, AddMonths(now, 1), false }));
}

// The lease expires at its due date (no grace), for a property with rent
TEST(PropertyRentRulesTests, Expired) {
	const Rate rate{ 1000, 30 * DAY, 0 };
	const int64_t now = 1'800'000'000;
	EXPECT_FALSE(IsExpired(std::nullopt, now - 90 * DAY, now)); // free
	EXPECT_FALSE(IsExpired(Rate{ 0, 30 * DAY, 0 }, now - DAY, now));
	EXPECT_FALSE(IsExpired(rate, 0, now));                      // no due date yet
	EXPECT_FALSE(IsExpired(rate, now + 1, now));
	EXPECT_TRUE(IsExpired(rate, now, now));
	EXPECT_TRUE(IsExpired(rate, now - DAY, now));
}

// The warnings: a week out down to five minutes, each step once its time before the due date has come
TEST(PropertyRentRulesTests, WarningSteps) {
	const Rate rate{ 1000, 30 * DAY, 0 };
	const int64_t due = 1'800'000'000;
	EXPECT_EQ(WarningStepAt(rate, due, due - 8 * DAY), std::nullopt);
	EXPECT_EQ(WarningStepAt(rate, due, due - 7 * DAY), 0u);
	EXPECT_EQ(WarningStepAt(rate, due, due - 4 * DAY), 0u);
	EXPECT_EQ(WarningStepAt(rate, due, due - 3 * DAY), 1u);
	EXPECT_EQ(WarningStepAt(rate, due, due - 2 * DAY), 1u);
	EXPECT_EQ(WarningStepAt(rate, due, due - DAY), 2u);
	EXPECT_EQ(WarningStepAt(rate, due, due - 12 * HOUR), 3u);
	EXPECT_EQ(WarningStepAt(rate, due, due - 6 * HOUR), 4u);
	EXPECT_EQ(WarningStepAt(rate, due, due - 3 * HOUR), 5u);
	EXPECT_EQ(WarningStepAt(rate, due, due - 2 * HOUR), 6u);
	EXPECT_EQ(WarningStepAt(rate, due, due - HOUR), 7u);
	EXPECT_EQ(WarningStepAt(rate, due, due - 30 * MINUTE), 8u);
	EXPECT_EQ(WarningStepAt(rate, due, due - 5 * MINUTE), 9u);
	EXPECT_EQ(WarningStepAt(rate, due, due - 1), 9u);
	// Once due, and for a free property, none
	EXPECT_EQ(WarningStepAt(rate, due, due), std::nullopt);
	EXPECT_EQ(WarningStepAt(std::nullopt, due, due - HOUR), std::nullopt);
	EXPECT_EQ(WarningStepAt(rate, 0, due), std::nullopt);
	// The time texts, as the locale's UGG_PM_RENEW_* have them
	EXPECT_EQ(WARNING_STEPS[0].timeKey, "UGG_PM_RENEW_ONE_WEEK");
	EXPECT_EQ(WARNING_STEPS[0].time, "1 week");
	EXPECT_EQ(WARNING_STEPS[9].timeKey, "UGG_PM_RENEW_FIVE_MINUTES");
	EXPECT_EQ(WARNING_STEPS[9].time, "five minutes");
}

TEST(PropertyRentRulesTests, WorldTemplate) {
	using namespace HotPropertySlots;
	const std::vector<TemplateRow> rows{ { 25218, 58001, "AGSmallProperty", 1, 1, 0 }, { 25166, 1150, "AGSmallProperty", 0, 1, 0 },
		{ 25168, 1151, "AGMedProperty", 1000, 1, 6 }, { 25250, 1150, "Other", 5, 1, 1 } };
	const std::vector<EntranceRow> entrances{ { 1150, "AGSmallProperty" }, { 1151, "AGMedProperty" } };
	ASSERT_NE(WorldTemplate(rows, entrances, 1150), nullptr);
	EXPECT_EQ(WorldTemplate(rows, entrances, 1150)->id, 25166u);
	EXPECT_EQ(WorldTemplate(rows, entrances, 1151)->minimumPrice, 1000);
	EXPECT_EQ(WorldTemplate(rows, entrances, 58001)->id, 25218u); // no entrance: its lowest row
	EXPECT_EQ(WorldTemplate(rows, entrances, 1), nullptr);
}

// The plaque's Renew: one more term from the old due date, or from now when it has lapsed, however early
TEST(PropertyRentRulesTests, Renew) {
	constexpr int64_t jan31 = 1801398896;
	const auto month = TemplateRate(1000, 1, 6);
	const auto days = TemplateRate(1, 29999, 1);
	// Early: from the old due date, never refused
	EXPECT_EQ(Renew(month, jan31, jan31 - 20 * DAY, 1000), (Renewal{ true, 1000, jan31 + 28 * DAY }));
	EXPECT_EQ(Renew(days, jan31, jan31 - 29000 * DAY, 5), (Renewal{ true, 1, jan31 + 29999 * DAY }));
	// Lapsed: from now
	EXPECT_EQ(Renew(month, jan31 - 10 * DAY, jan31, 1000), (Renewal{ true, 1000, jan31 + 28 * DAY }));
	// Never rented: from now
	EXPECT_EQ(Renew(days, 0, jan31, 1), (Renewal{ true, 1, jan31 + 29999 * DAY }));
	// Short of the price: refused, nothing changes
	EXPECT_EQ(Renew(month, jan31, jan31 - DAY, 999), (Renewal{ false, 0, jan31 }));
	// Free: nothing to pay, the due date stays
	EXPECT_EQ(Renew(std::nullopt, jan31, jan31 - DAY, 0), (Renewal{ true, 0, jan31 }));
}

TEST(PropertyRentRulesTests, DayOfMonth) {
	EXPECT_EQ(DayOfMonth(1801398896), 31u); // 2027-01-31 12:34:56 UTC
	EXPECT_EQ(DayOfMonth(1797292800), 15u); // 2026-12-15 00:00:00 UTC
	EXPECT_EQ(DayOfMonth(0), 0u);
	EXPECT_EQ(DayOfMonth(-5), 0u);
}

namespace {
	// How the 1.10.64 client reads the plaque's rent: a periodType of 1 to 7 is lapsed once rentDueDate has passed,
	// one above 7 always, and 0 never
	bool ClientShowsLapsed(const PlaqueRent& plaque, const int64_t now) {
		if (plaque.periodType == 0) return false;
		if (plaque.periodType < 0 || plaque.periodType > 7) return true;
		return plaque.rentDueDate < now;
	}
}

// Rent off or a free world: the plaque gets a free property, which the client never shows as lapsed (a rented
// Headspace and an NS property were shown as not rented when their template's period went with no due date)
TEST(PropertyRentRulesTests, PlaqueRentWithoutRentIsFree) {
	constexpr int64_t now = 1797445864;
	EXPECT_EQ(ForPlaque(std::nullopt, true, 0), PlaqueRent{});
	EXPECT_EQ(ForPlaque(std::nullopt, false, 0), PlaqueRent{});
	EXPECT_EQ(ForPlaque(Rate{ 0, 30 * DAY, 0 }, true, 0), PlaqueRent{});
	EXPECT_FALSE(ClientShowsLapsed(ForPlaque(std::nullopt, true, 0), now));
}

TEST(PropertyRentRulesTests, PlaqueRentUnderRent) {
	constexpr int64_t now = 1797445864;
	// Headspace: 1 coin each 29999 days
	const auto headspace = TemplateRate(1, 29999, 1);
	EXPECT_EQ(ForPlaque(headspace, false, 0), (PlaqueRent{ 1, 29999, 1, 0 }));
	EXPECT_EQ(ForPlaque(headspace, true, now + DAY), (PlaqueRent{ 1, 29999, 1, now + DAY }));
	EXPECT_FALSE(ClientShowsLapsed(ForPlaque(headspace, true, now + DAY), now));
	// A property world: 1000 coins a month
	const auto monthly = TemplateRate(1000, 1, 6);
	EXPECT_EQ(ForPlaque(monthly, true, now + DAY), (PlaqueRent{ 1000, 1, 6, now + DAY }));
	// Its due date has passed: lapsed, as the server's own rule has it
	EXPECT_TRUE(ClientShowsLapsed(ForPlaque(monthly, true, now - 1), now));
	EXPECT_TRUE(IsExpired(monthly, now - 1, now));
	// Rented while rent was off: no due date yet, so not lapsed (the server doesn't expire it either)
	EXPECT_EQ(ForPlaque(monthly, true, 0), (PlaqueRent{ 1000, 1, 0, 0 }));
	EXPECT_FALSE(ClientShowsLapsed(ForPlaque(monthly, true, 0), now));
	EXPECT_FALSE(IsExpired(monthly, 0, now));
	// The dashboard's period, in days
	EXPECT_EQ(ForPlaque(Rate{ 50, 7 * DAY, 0 }, false, 0), (PlaqueRent{ 50, 7, 1, 0 }));
}

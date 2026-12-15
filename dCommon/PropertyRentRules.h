#ifndef __PROPERTYRENTRULES__H__
#define __PROPERTYRENTRULES__H__

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

/**
 * Property rent (issue #943), the rules without the game around them so they can be unit tested. Off unless
 * property_rent_enabled is on. A property world's rent comes from its PropertyTemplate row (minimumPrice coins every
 * rentDuration x durationType), unless the dashboard's Property Rent page sets another price or period for the world.
 * A price of 0 (Block Yard's) or durationType 0 (forever) means the property is free.
 *
 * The first rent is paid when the property is rented (at the vendor, or when a Headspace is claimed), and its next
 * rent is due one period later.
 *
 * Rent is charged when the owner's character loads in any world. Paying moves the due date one period on from now
 * (missed periods are not charged afterwards). If the owner can't pay, the rent is overdue: after the grace period
 * the property is made private and can't be made public (or best friends only) again until the rent is paid, like
 * live. Nothing on the property changes.
 */
namespace PropertyRentRules {
	constexpr int64_t DAY = 24 * 60 * 60;

	struct Rate {
		int64_t price{};         // coins per period; 0: free
		int64_t periodSeconds{}; // the period's length (a calendar period's nominal length: 30 days a month)
		int32_t months{};        // more than 0: the period is this many calendar months
		bool operator==(const Rate&) const = default;
	};

	/**
	 * PropertyTemplate's durationType, the unit of rentDuration (the zone file's property path holds the same unit and
	 * count). The data has 0 (forever: no rent, Block Yard), 1 (days: the test templates rent for 7, the Headspaces for
	 * 29999) and 6 (calendar months: every property world rents for 1). Nothing names the other values and no data uses
	 * them; they are read as 30-day months.
	 */
	enum class eDurationType : int32_t {
		Forever = 0,
		Days = 1,
		Months = 6,
	};

	// The template's rent; nullopt when it has none (no price, no period, or forever)
	inline std::optional<Rate> TemplateRate(int64_t minimumPrice, int32_t rentDuration, int32_t durationType) {
		if (minimumPrice <= 0 || rentDuration <= 0 || durationType == static_cast<int32_t>(eDurationType::Forever)) return std::nullopt;
		const auto count = static_cast<int64_t>(rentDuration);
		if (durationType == static_cast<int32_t>(eDurationType::Days)) return Rate{ minimumPrice, count * DAY, 0 };
		if (durationType == static_cast<int32_t>(eDurationType::Months)) return Rate{ minimumPrice, count * 30 * DAY, rentDuration };
		return Rate{ minimumPrice, count * 30 * DAY, 0 };
	}

	// `from` (UTC seconds) moved on by whole calendar months: the same day of the month at the same time, or the last
	// day of a shorter month
	inline int64_t AddMonths(const int64_t from, const int32_t months) {
		using namespace std::chrono;
		const sys_seconds time{ seconds{ from } };
		const auto day = floor<days>(time);
		const year_month_day date{ day };
		const auto target = year_month{ date.year(), date.month() } + std::chrono::months{ months };
		const auto last = year_month_day_last{ target.year(), month_day_last{ target.month() } }.day();
		const sys_days moved{ year_month_day{ target.year(), target.month(), std::min(date.day(), last) } };
		return (moved + (time - day)).time_since_epoch().count();
	}

	// When the next rent is due after a period paid at `from`
	inline int64_t NextDue(const Rate& rate, const int64_t from) {
		return rate.months > 0 ? AddMonths(from, rate.months) : from + rate.periodSeconds;
	}

	// A dashboard override (price 0 makes the world free); a period of 0 days keeps the template's
	inline std::optional<Rate> Resolve(const std::optional<Rate>& fromTemplate, std::optional<int64_t> overridePrice, std::optional<int64_t> overrideDays) {
		if (!overridePrice && !overrideDays) return fromTemplate;
		const int64_t price = overridePrice.value_or(fromTemplate ? fromTemplate->price : 0);
		if (price <= 0) return std::nullopt;
		// The dashboard's period is in days; without one the template's period (calendar months included) is kept
		if (overrideDays && *overrideDays > 0) return Rate{ price, *overrideDays * DAY, 0 };
		if (fromTemplate) return Rate{ price, fromTemplate->periodSeconds, fromTemplate->months };
		return Rate{ price, 30 * DAY, 0 };
	}

	enum class eOutcome : uint8_t {
		NOT_DUE, // nothing to do
		PAID,    // charge `charge` coins; the next rent is due at newDue
		UNPAID,  // due but the owner can't pay; overdue says whether the grace period is over
	};

	struct Decision {
		eOutcome outcome{};
		int64_t charge{};
		int64_t newDue{};
		bool overdue{};
		bool operator==(const Decision&) const = default;
	};

	/**
	 * What to do when the owner loads. due: when the rent is due (0: never charged yet, due now); coins: what the owner
	 * has; grace: seconds after the due date before an unpaid property is made private.
	 */
	inline Decision Decide(const std::optional<Rate>& rate, int64_t due, int64_t now, int64_t coins, int64_t grace) {
		if (!rate || rate->price <= 0) return { eOutcome::NOT_DUE, 0, due, false };
		if (due > now) return { eOutcome::NOT_DUE, 0, due, false };
		if (coins >= rate->price) return { eOutcome::PAID, rate->price, NextDue(*rate, now), false };
		// Never charged before counts as due from now, so the grace period starts now
		const int64_t dueFrom = due == 0 ? now : due;
		return { eOutcome::UNPAID, 0, dueFrom, now >= dueFrom + std::max<int64_t>(grace, 0) };
	}

	struct Renewal {
		bool paid{};      // false: the player can't pay (the plaque shows "not enough coins")
		int64_t charge{};
		int64_t newDue{};
		bool operator==(const Renewal&) const = default;
	};

	/**
	 * The plaque's Renew: one more term, paid now, from the old due date (or from now when it has lapsed), however
	 * early. A free property is renewed for nothing and its due date stays.
	 */
	inline Renewal Renew(const std::optional<Rate>& rate, int64_t due, int64_t now, int64_t coins) {
		if (!rate || rate->price <= 0) return { true, 0, due };
		if (coins < rate->price) return { false, 0, due };
		return { true, rate->price, NextDue(*rate, std::max(due, now)) };
	}

	// The day of the month (UTC) a due date falls on; 0 for none
	inline uint32_t DayOfMonth(const int64_t due) {
		if (due <= 0) return 0;
		using namespace std::chrono;
		const year_month_day date{ floor<days>(sys_seconds{ seconds{ due } }) };
		return static_cast<uint32_t>(date.day());
	}

	// Whether an unpaid property must be private: rent that was due (a charge was attempted) and the grace period is over
	inline bool IsOverdue(const std::optional<Rate>& rate, int64_t due, int64_t now, int64_t grace) {
		return rate && rate->price > 0 && due > 0 && now >= due + std::max<int64_t>(grace, 0);
	}
}

#endif  //!__PROPERTYRENTRULES__H__

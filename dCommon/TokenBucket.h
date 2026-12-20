#pragma once

#include <algorithm>
#include <chrono>

/**
 * A rate limit: allows bursts of up to capacity events, and refills at perSecond events a second
 */
class TokenBucket {
public:
	using Clock = std::chrono::steady_clock;

	TokenBucket(const float capacity, const float perSecond, const Clock::time_point now)
		: m_Capacity{ capacity }, m_PerSecond{ perSecond }, m_Tokens{ capacity }, m_Updated{ now } {}

	/**
	 * Takes one event's token
	 * @return Whether there was one. Nothing is taken when there wasn't.
	 */
	[[nodiscard]] bool TryTake(const Clock::time_point now) {
		m_Tokens = Tokens(now);
		m_Updated = std::max(m_Updated, now);
		if (m_Tokens < 1.0f) return false;

		m_Tokens -= 1.0f;
		return true;
	}

	// Whether it has refilled completely, so forgetting it and starting a new one changes nothing
	[[nodiscard]] bool IsFull(const Clock::time_point now) const {
		return Tokens(now) >= m_Capacity;
	}

private:
	float m_Capacity{};
	float m_PerSecond{};
	float m_Tokens{};
	Clock::time_point m_Updated{};

	float Tokens(const Clock::time_point now) const {
		const std::chrono::duration<float> elapsed = now - m_Updated;
		return std::min(m_Capacity, m_Tokens + std::max(elapsed.count(), 0.0f) * m_PerSecond);
	}
};

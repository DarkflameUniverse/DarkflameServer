#pragma once

#include "Entity.h"

#include <map>
#include <memory>

struct TradeItem {
	LWOOBJID itemId;
	LOT itemLot;
	uint32_t itemCount;
};

class Trade {
public:
	explicit Trade(LWOOBJID tradeId, LWOOBJID participantA, LWOOBJID participantB);
	~Trade();

	LWOOBJID GetTradeId() const;

	bool IsParticipant(LWOOBJID playerId) const;

	LWOOBJID GetParticipantA() const;
	LWOOBJID GetParticipantB() const;

	Entity* GetParticipantAEntity() const;
	Entity* GetParticipantBEntity() const;

	void SetCoins(LWOOBJID participant, uint64_t coins);
	void SetItems(LWOOBJID participant, std::vector<TradeItem> items);
	/**
	 * Accepts the trade for a participant. The trade completes once both participants sent their second accept.
	 * @param participant The participant that accepted
	 * @param first Whether this is the first of the two accepts, or the second one that confirms the trade
	 */
	void SetAccepted(LWOOBJID participant, bool first);

	void Complete();
	void Cancel(const LWOOBJID canceller);

	/**
	 * Shows the offer of a participant to the other participant
	 * @param participant The participant whose offer to show
	 * @return false if the offer is not something the participant can give, in which case nothing is sent
	 */
	[[nodiscard]] bool SendUpdateToOther(LWOOBJID participant);

private:
	// What was accepted is no longer what is being offered, so both participants have to accept again
	void ResetAccepted();

	LWOOBJID m_TradeId = LWOOBJID_EMPTY;
	LWOOBJID m_ParticipantA = LWOOBJID_EMPTY;
	LWOOBJID m_ParticipantB = LWOOBJID_EMPTY;

	uint64_t m_CoinsA = 0;
	uint64_t m_CoinsB = 0;

	std::vector<TradeItem> m_ItemsA{};
	std::vector<TradeItem> m_ItemsB{};

	bool m_FirstAcceptedA = false;
	bool m_FirstAcceptedB = false;

	bool m_AcceptedA = false;
	bool m_AcceptedB = false;
};


class TradingManager {
public:
	static TradingManager* Instance() {
		if (!m_Address) {
			m_Address = new TradingManager();
		}

		return m_Address;
	}

	const std::unique_ptr<Trade>& GetTrade(LWOOBJID tradeId) const;
	const std::unique_ptr<Trade>& GetPlayerTrade(LWOOBJID playerId) const;
	void CancelTrade(const LWOOBJID canceller, LWOOBJID tradeId, const bool sendCancelMessage = true);
	void NewTrade(LWOOBJID participantA, LWOOBJID participantB);

private:
	static TradingManager* m_Address; //For singleton method

	std::unordered_map<LWOOBJID, std::unique_ptr<Trade>> trades;
};

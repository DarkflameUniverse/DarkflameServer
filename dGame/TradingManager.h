#pragma once

#include "Entity.h"
#include "TradeComponent.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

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
	void SetAccepted(LWOOBJID participant, bool value);

	/**
	 * Whether a participant has given their final accept
	 */
	bool GetAccepted(LWOOBJID participant) const;

	/**
	 * Takes back both final accepts. A changed offer does this, as both clients do when one arrives.
	 */
	void ResetAccepted();

	/**
	 * Whether the trade can be performed as it stands: both players are in the world, have the coins asked of them,
	 * hold the items they offered in the quantities offered (and still of the kind the trade window takes) and have
	 * room for what they get
	 */
	bool CanPerform() const;

	/**
	 * Performs the trade if CanPerform, else changes nothing
	 */
	void Complete();
	void Cancel(const LWOOBJID canceller);

	void SendUpdateToOther(LWOOBJID participant);

private:
	LWOOBJID m_TradeId = LWOOBJID_EMPTY;
	LWOOBJID m_ParticipantA = LWOOBJID_EMPTY;
	LWOOBJID m_ParticipantB = LWOOBJID_EMPTY;

	uint64_t m_CoinsA = 0;
	uint64_t m_CoinsB = 0;

	std::vector<TradeItem> m_ItemsA{};
	std::vector<TradeItem> m_ItemsB{};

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

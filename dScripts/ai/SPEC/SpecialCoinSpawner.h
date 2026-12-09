#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class SpecialCoinSpawner : public CppScripts::Script {
public:
	SpecialCoinSpawner(uint32_t CurrencyDenomination) {
		m_CurrencyDenomination = CurrencyDenomination;
	};
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg);
private:
	int32_t m_CurrencyDenomination = 0;
};

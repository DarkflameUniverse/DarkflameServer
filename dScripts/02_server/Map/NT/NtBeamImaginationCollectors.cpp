#include "NtBeamImaginationCollectors.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

void NtBeamImaginationCollectors::OnStartup(Entity* self) {
	self->AddTimer("PlayFX", GetRandomNum(self));
}

int32_t NtBeamImaginationCollectors::GetRandomNum(Entity* self) {
	// (the last wait is the collector's own "lastRandom" self variable)
	const auto lastRandom = self->GetVar<int32_t>(u"lastRandom");
	int32_t randNum = lastRandom;

	while (randNum == lastRandom) {
		randNum = GeneralUtils::GenerateRandomNumber<int32_t>(m_RandMin, m_RandMax);
	}

	self->SetVar<int32_t>(u"lastRandom", randNum);

	return randNum;
}

void NtBeamImaginationCollectors::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&NtBeamImaginationCollectors::OnTimerDone>();
}

void NtBeamImaginationCollectors::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName != "PlayFX") {
		return;
	}

	GameMessages::PlayFXEffect(self->GetObjectID(), -1, m_FxName, "Beam").Send(UNASSIGNED_SYSTEM_ADDRESS);

	self->AddTimer("PlayFX", GetRandomNum(self));
}

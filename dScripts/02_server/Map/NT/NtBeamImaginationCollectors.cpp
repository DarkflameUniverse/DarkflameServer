#include "NtBeamImaginationCollectors.h"
#include "GeneralUtils.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

void NtBeamImaginationCollectors::OnStartup(Entity* self) {
	self->AddTimer("PlayFX", GetRandomNum());
}

int32_t NtBeamImaginationCollectors::GetRandomNum() {
	int32_t randNum = m_LastRandom;

	while (randNum == m_LastRandom) {
		randNum = GeneralUtils::GenerateRandomNumber<int32_t>(m_RandMin, m_RandMax);
	}

	m_LastRandom = randNum;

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

	self->AddTimer("PlayFX", GetRandomNum());
}

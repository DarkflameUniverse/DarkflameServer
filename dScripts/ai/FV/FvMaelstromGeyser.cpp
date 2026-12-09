#include "FvMaelstromGeyser.h"
#include "SkillComponent.h"

void FvMaelstromGeyser::OnStartup(Entity* self) {
	self->AddTimer(m_StartSkillTimerName, m_StartSkillTimerTime);
	self->AddTimer(m_KillSelfTimerName, m_KillSelfTimerTime);
}

void FvMaelstromGeyser::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvMaelstromGeyser::OnTimerDone>();
}

void FvMaelstromGeyser::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == m_StartSkillTimerName) {
		auto* skillComponent = self->GetComponent<SkillComponent>();
		skillComponent->CalculateBehavior(m_SkillID, m_BehaviorID, LWOOBJID_EMPTY, true);
	}
	if (timerName == m_KillSelfTimerName) {
		self->Smash(LWOOBJID_EMPTY, eKillType::SILENT);
	}
}


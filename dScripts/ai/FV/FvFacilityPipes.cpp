#include "FvFacilityPipes.h"
#include "GameMessages.h"

void FvFacilityPipes::OnFireEventServerSide(Entity& self, Entity& player, const GameMessages::FireEventServerSide& event) {
	if (event.args == "startFX") {
		GameMessages::SendPlayFXEffect(self.GetObjectID(), m_LeftPipeEffectID, m_EffectType, m_LeftPipeEffectName);
		GameMessages::SendPlayFXEffect(self.GetObjectID(), m_RightPipeEffectID, m_EffectType, m_RightPipeEffectName);
		GameMessages::SendPlayFXEffect(self.GetObjectID(), m_ImaginationCanisterEffectID, m_EffectType, m_ImaginationCanisterEffectName);
	}
}

#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class FvFacilityPipes : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
private:
	const std::u16string m_EffectType = u"create";
	const std::string m_LeftPipeEffectName = "LeftPipeOff";
	const int32_t m_LeftPipeEffectID = 2774;
	const std::string m_RightPipeEffectName = "RightPipeOff";
	const int32_t m_RightPipeEffectID = 2777;
	const std::string m_ImaginationCanisterEffectName = "imagination_canister";
	const int32_t m_ImaginationCanisterEffectID = 2750;
};

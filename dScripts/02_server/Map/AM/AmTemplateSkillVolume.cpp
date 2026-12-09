#include "AmTemplateSkillVolume.h"
#include "GeneralUtils.h"
#include "MissionComponent.h"

void AmTemplateSkillVolume::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AmTemplateSkillVolume::OnSkillEventFired>();
}

void AmTemplateSkillVolume::OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg) {
	[[maybe_unused]] Entity* caster = msg.caster;
	[[maybe_unused]] const std::string& message = msg.message;
	if (message != "NinjagoSpinAttackEvent") {
		return;
	}

	auto* missionComponent = caster->GetComponent<MissionComponent>();

	const auto missionIDsVariable = GeneralUtils::UTF16ToWTF8(self->GetVar<std::u16string>(u"missions"));
	const auto missionIDs = GeneralUtils::SplitString(missionIDsVariable, '_');

	for (const auto& missionIDStr : missionIDs) {
		const auto missionID = GeneralUtils::TryParse<uint32_t>(missionIDStr);
		if (!missionID) continue;

		missionComponent->ForceProgressTaskType(missionID.value(), 1, 1, false);
	}
}

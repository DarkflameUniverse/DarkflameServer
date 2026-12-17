#include "GpButtons.h"

#include "Entity.h"
#include "EntityManager.h"
#include "CombatMessages.h"
#include "ObjectMessages.h"
#include "SkillComponent.h"
#include "eTerminateType.h"

#include <array>

void GpPlace::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GpPlace::OnUse>();
}

void GpPlace::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	if (event.user) GpUse::End(*event.user, *self);
	constexpr std::array<const char*, 7> groups = { "GP_Pad", "GP_Bounce", "GP_Climb", "GP_Misc", "GP_Trap", "GP_Blocker", "GP_ALL" };
	for (const auto* const group : groups) {
		const auto controls = Game::entityManager->GetEntitiesInGroup(group);
		// A missing group is an error in the original script, which ends it there
		if (controls.empty()) return;
		controls.front()->NotifyObject(self, m_NotifyName);
	}
}

void GpReset::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GpReset::OnUse>();
}

void GpReset::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	if (event.user) {
		GpSpeed::End(*event.user);
		GpUse::End(*event.user, *self);
	}
	constexpr std::array<LOT, 7> controlLots = { 5899, 5900, 5901, 5925, 5926, 5927, 5855 };
	for (auto* const control : Game::entityManager->GetEntitiesInGroup("GP_Control")) {
		if (std::ranges::find(controlLots, control->GetLOT()) != controlLots.end()) control->NotifyObject(self, "reset");
	}
}

void GpLevel::OnStartup(Entity* self) {
	self->AddToGroup("Level");
}

void GpSpeed::AllowCast(Entity& user, const Entity& self, const uint32_t skillID) {
	auto* const skills = user.GetComponent<SkillComponent>();
	if (!skills) return;
	skills->AllowScriptCast(skillID, { self.GetObjectID() });
	std::set<LWOOBJID> buttons;
	for (const auto lot : NORMAL_SPEED_BUTTONS) {
		for (const auto* const button : Game::entityManager->GetEntitiesByLOT(lot)) buttons.insert(button->GetObjectID());
	}
	skills->AllowScriptCast(NORMAL_SKILL, std::move(buttons));
}

void GpSpeed::End(Entity& user) {
	auto* const skills = user.GetComponent<SkillComponent>();
	if (!skills) return;
	skills->CancelSkillCast();
	GameMessages::CancelSkillCast cancel;
	cancel.target = user.GetObjectID();
	cancel.SendToClient(user.GetSystemAddress());
}

void GpStopPlay::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GpStopPlay::OnUse>();
}

void GpStopPlay::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	if (!event.user) return;
	GpSpeed::End(*event.user);
	GpUse::End(*event.user, *self);
}

void GpPlay::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GpPlay::OnUse>();
}

void GpPlay::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	if (!event.user) return;
	GpSpeed::AllowCast(*event.user, *self, GpSpeed::PLAY_SKILL);
	GpUse::End(*event.user, *self);
}

void GpUse::End(const Entity& user, const Entity& self) {
	GameMessages::TerminateInteraction(user.GetObjectID(), eTerminateType::FROM_INTERACTION, self.GetObjectID()).Send(user.GetSystemAddress());
}

void GpEndUse::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GpEndUse::OnUse>();
}

void GpEndUse::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	if (event.user) GpUse::End(*event.user, *self);
}

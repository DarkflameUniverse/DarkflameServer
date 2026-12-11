#include "GpButtons.h"

#include "Entity.h"
#include "EntityManager.h"

#include <array>

void GpPlace::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GpPlace::OnUse>();
}

void GpPlace::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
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
	constexpr std::array<LOT, 7> controlLots = { 5899, 5900, 5901, 5925, 5926, 5927, 5855 };
	for (auto* const control : Game::entityManager->GetEntitiesInGroup("GP_Control")) {
		if (std::ranges::find(controlLots, control->GetLOT()) != controlLots.end()) control->NotifyObject(self, "reset");
	}
}

void GpLevel::OnStartup(Entity* self) {
	self->AddToGroup("Level");
}

#include "VeMissionConsole.h"
#include "FlagComponent.h"
#include "GeneralUtils.h"
#include "InventoryComponent.h"
#include "Character.h"
#include "GameMessages.h"
#include "ObjectMessages.h"
#include "Loot.h"
#include "eTerminateType.h"

void VeMissionConsole::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&VeMissionConsole::OnUse>();
}

void VeMissionConsole::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	// No live samples of this drop: kept sourced from the console
	Loot::DropActivityLoot(user, self->GetObjectID(), 12551, 0, false);

	auto* inventoryComponent = user->GetComponent<InventoryComponent>();
	if (inventoryComponent != nullptr) {
		inventoryComponent->AddItem(12547, 1, eLootSourceType::NONE);  // Add the panel required for pickup
	}

	// The flag to set is 101<number>
	const auto flagNumber = self->GetVar<std::u16string>(m_NumberVariable);
	const int32_t flag = GeneralUtils::TryParse("101" + GeneralUtils::UTF16ToWTF8(flagNumber), 0);

	auto* const flagComponent = user->GetComponent<FlagComponent>();
	if (flagComponent != nullptr) {
		flagComponent->SetFlag(flag, true);
	}

	GameMessages::NotifyClientObject(self->GetObjectID(), u"").Send(UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::TerminateInteraction(user->GetObjectID(), eTerminateType::FROM_INTERACTION, self->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);
}

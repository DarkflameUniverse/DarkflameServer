#include "TokenConsoleServer.h"
#include "FlagComponent.h"
#include "InventoryComponent.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "Character.h"
#include "eReplicaComponentType.h"
#include "eTerminateType.h"
#include "ePlayerFlag.h"

//2021-05-03 - max - added script, omitted some parts related to inheritance in lua which we don't need

void TokenConsoleServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&TokenConsoleServer::OnUse>();
}

void TokenConsoleServer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* inv = static_cast<InventoryComponent*>(user->GetComponent(eReplicaComponentType::INVENTORY));

	//make sure the user has the required amount of infected bricks
	if (inv && inv->GetLotCount(6194) >= bricksToTake) {
		//yeet the bricks
		inv->RemoveItem(6194, bricksToTake, eInventoryType::ALL);

		//play sound
		if (self->HasVar(u"sound1")) {
			GameMessages::PlayNDAudioEmitter(self->GetObjectID(), self->GetVarAsString(u"sound1")).Send(UNASSIGNED_SYSTEM_ADDRESS);
		}

		//figure out which faction the player belongs to:
		auto* const flagComponent = user->GetComponent<FlagComponent>();
		if (!flagComponent) return;
		// At this point the player has to be in a faction.
		LOT tokenLOT = 0;
		if (flagComponent->GetFlag(ePlayerFlag::VENTURE_FACTION)) //venture
			tokenLOT = 8321;
		else if (flagComponent->GetFlag(ePlayerFlag::ASSEMBLY_FACTION)) //assembly
			tokenLOT = 8318;
		else if (flagComponent->GetFlag(ePlayerFlag::PARADOX_FACTION)) //paradox
			tokenLOT = 8320;
		else if (flagComponent->GetFlag(ePlayerFlag::SENTINEL_FACTION)) //sentinel
			tokenLOT = 8319;
		inv->AddItem(tokenLOT, tokensToGive, eLootSourceType::NONE);
	}

	GameMessages::TerminateInteraction(user->GetObjectID(), eTerminateType::FROM_INTERACTION, self->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);
}

#include "GfRaceInstancer.h"

#include "ActivityMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GeneralUtils.h"
#include "InventoryComponent.h"
#include "Item.h"
#include "ObjectMessages.h"
#include "ProximityMonitorComponent.h"
#include "ScriptMessages.h"

#include <vector>

void GfRaceInstancer::OnStartup(Entity* self) {
	// The proximity is one short of the interaction distance
	self->SetProximityRadius(self->GetInteractionDistance() - 1.0f, "Interaction_Distance");
}

void GfRaceInstancer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&GfRaceInstancer::OnMatchGetDataForPlayer>();
	registrar.Register<&GfRaceInstancer::OnCheckWithinBounds>();
}

void GfRaceInstancer::OnMatchGetDataForPlayer(Entity* self, GameMessages::MatchGetDataForPlayer& msg) {
	msg.bOK = false;
	const auto choice = msg.playerChoices.values.find(u"droppedItem");
	if (choice == msg.playerChoices.values.end() || !choice->second) return;
	GameMessages::GetActivityID activity;
	activity.target = self->GetObjectID();
	self->HandleMsg(activity);
	if (activity.activityID != msg.activityID) return;

	const auto itemID = GeneralUtils::TryParse<LWOOBJID>(choice->second->GetValueAsString());
	auto* const player = Game::entityManager->GetEntity(msg.player);
	if (!itemID || !player) return;
	auto* const inventory = player->GetComponent<InventoryComponent>();
	const auto* const item = inventory ? inventory->FindItemById(*itemID) : nullptr;
	if (!item || item->GetCount() < 1 || item->GetLot() != RACE_CAR) return;

	// For the destination map
	msg.finalValues.Insert<LWOOBJID>(u"droppedItem", *itemID);
	msg.bOK = true;
	msg.points = 1;
}

void GfRaceInstancer::OnCheckWithinBounds(Entity* self, GameMessages::CheckWithinBounds& msg) {
	auto* const proximity = self->GetComponent<ProximityMonitorComponent>();
	if (!proximity) return;
	// The item's owner, if they are in range
	for (const auto objectID : proximity->GetProximityObjects("Interaction_Distance")) {
		auto* const player = Game::entityManager->GetEntity(objectID);
		auto* const inventory = player ? player->GetComponent<InventoryComponent>() : nullptr;
		if (!inventory || !inventory->FindItemById(msg.requestingObj)) continue;

		self->SetNetworkVar<LWOOBJID>(u"bPassedCheck", std::vector<LWOOBJID>{ objectID, msg.requestingObj });
		const auto preconditions = self->GetVar<std::u16string>(u"CheckPrecondition");
		bool canUse = true;
		if (!preconditions.empty()) {
			GameMessages::CheckListOfPreconditionsFromLua check;
			check.target = objectID;
			check.PreconditionsToCheck = GeneralUtils::UTF16ToWTF8(preconditions);
			player->HandleMsg(check);
			canUse = check.bPass;
		}
		msg.altMessage = GeneralUtils::ASCIIToUTF16(canUse ? DOUBLE_CLICK_MESSAGE : DONT_DISPLAY);
		break;
	}
}

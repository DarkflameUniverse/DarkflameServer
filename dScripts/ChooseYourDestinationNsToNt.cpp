#include "ChooseYourDestinationNsToNt.h"
#include "CharacterComponent.h"
#include "Character.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "eTerminateType.h"
#include "Amf3.h"

void ChooseYourDestinationNsToNt::FillChoiceBoxArgs(const Entity& self, AMFArrayValue& args) {
	args.Insert("callbackClient", std::to_string(self.GetObjectID()));
	args.Insert("strIdentifier", "choiceDoor");
	args.Insert("title", "%[UI_CHOICE_DESTINATION]");

	auto& choiceOptions = *args.InsertArray("options");

	auto& nsArgs = *choiceOptions.PushArray();
	nsArgs.Insert("image", "textures/ui/zone_thumnails/Nimbus_Station.dds");
	nsArgs.Insert("caption", "%[UI_CHOICE_NS]");
	nsArgs.Insert("identifier", "zoneID_1200");
	nsArgs.Insert("tooltipText", "%[UI_CHOICE_NS_HOVER]");

	auto& ntArgs = *choiceOptions.PushArray();
	ntArgs.Insert("image", "textures/ui/zone_thumnails/Nexus_Tower.dds");
	ntArgs.Insert("caption", "%[UI_CHOICE_NT]");
	ntArgs.Insert("identifier", "zoneID_1900");
	ntArgs.Insert("tooltipText", "%[UI_CHOICE_NT_HOVER]");
}

bool ChooseYourDestinationNsToNt::CheckChoice(Entity* self, Entity* player) {
	const auto choiceZoneID = self->GetVar<int32_t>(u"choiceZone");
	const auto newZoneID = self->GetVar<int32_t>(u"currentZone");

	if (newZoneID == choiceZoneID) {
		auto* const characterComponent = player->GetComponent<CharacterComponent>();

		if (characterComponent == nullptr) {
			return false;
		}

		if (characterComponent->HasBeenToWorld(1900)) {
			return true;
		}

		self->SetVar(u"transferZoneID", GeneralUtils::to_u16string(1200));
		self->SetVar<std::u16string>(u"teleportString", u"UI_TRAVEL_TO_NS");

		return false;
	}

	return false;
}

void ChooseYourDestinationNsToNt::SetDestination(Entity* self, Entity* player) {
	const auto currentMap = self->GetVar<int32_t>(u"currentZone");
	auto newMap = self->GetVar<int32_t>(u"choiceZone");

	if (currentMap == newMap) {
		newMap = 1200;
	}

	self->SetVar(u"transferZoneID", GeneralUtils::to_u16string(newMap));
}

void ChooseYourDestinationNsToNt::BaseChoiceBoxRespond(Entity* self, Entity* sender, int32_t button, const std::u16string& buttonIdentifier, const std::u16string& identifier) {
	if (button != -1) {
		const auto newMapStr = GeneralUtils::UTF16ToWTF8(buttonIdentifier).substr(7, -1);
		const auto newMap = GeneralUtils::TryParse<int32_t>(newMapStr);
		
		if (!newMap) return;

		std::u16string strText = u"";

		if (newMap == 1200) {
			strText = u"UI_TRAVEL_TO_NS";
		} else {
			strText = u"UI_TRAVEL_TO_NEXUS_TOWER";
		}

		self->SetVar(u"teleportString", strText);
		self->SetVar(u"transferZoneID", GeneralUtils::to_u16string(newMap.value()));

		GameMessages::DisplayMessageBox messageBox;
		messageBox.target = sender->GetObjectID();
		messageBox.bShow = true;
		messageBox.callbackClient = self->GetObjectID();
		messageBox.identifier = u"TransferBox";
		messageBox.imageID = 0;
		messageBox.text = strText;
		messageBox.userData = u"";
		messageBox.Send(sender->GetSystemAddress());
	} else {
		GameMessages::TerminateInteraction(sender->GetObjectID(), eTerminateType::FROM_INTERACTION, self->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);
	}
}

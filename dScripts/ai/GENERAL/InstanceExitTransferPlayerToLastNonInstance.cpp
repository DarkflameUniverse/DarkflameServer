#include "InstanceExitTransferPlayerToLastNonInstance.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "ObjectMessages.h"
#include "CharacterComponent.h"
#include "Character.h"
#include "dServer.h"
#include "eTerminateType.h"

void InstanceExitTransferPlayerToLastNonInstance::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&InstanceExitTransferPlayerToLastNonInstance::OnUse>();
	registrar.Register<&InstanceExitTransferPlayerToLastNonInstance::OnMessageBoxResponse>();
}

void InstanceExitTransferPlayerToLastNonInstance::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto transferText = self->GetVar<std::u16string>(u"transferText");
	if (transferText.empty())
		transferText = u"DRAGON_EXIT_QUESTION";

	GameMessages::DisplayMessageBox messageBox;
	messageBox.target = user->GetObjectID();
	messageBox.bShow = true;
	messageBox.callbackClient = self->GetObjectID();
	messageBox.identifier = u"Instance_Exit";
	messageBox.imageID = 1;
	messageBox.text = transferText;
	messageBox.userData = u"";
	messageBox.Send(user->GetSystemAddress());
}

void InstanceExitTransferPlayerToLastNonInstance::OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	[[maybe_unused]] const std::u16string& userData = event.msg.userData;
	if (!sender->IsPlayer()) return;
	
	auto* character = sender->GetCharacter();
	if (character != nullptr) {
		if (identifier == u"Instance_Exit" && button == 1) {
			auto lastInstance = character->GetLastNonInstanceZoneID();

			// Sanity check
			if (lastInstance == 0) {
				switch (Game::server->GetZoneID()) {
				case 2001:
					lastInstance = 2000;
					break;
				case 1402:
					lastInstance = 1400;
					break;
				default:
					lastInstance = 1100;
					break;
				}
			}

			auto* characterComponent = sender->GetComponent<CharacterComponent>();
			if (characterComponent) characterComponent->SendToZone(lastInstance);
		}
	}

	GameMessages::TerminateInteraction(sender->GetObjectID(), eTerminateType::FROM_INTERACTION, self->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);
}



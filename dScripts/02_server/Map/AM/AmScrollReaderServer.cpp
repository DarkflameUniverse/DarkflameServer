#include "AmScrollReaderServer.h"
#include "MissionComponent.h"

void AmScrollReaderServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AmScrollReaderServer::OnMessageBoxResponse>();
}

void AmScrollReaderServer::OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] int32_t button = event.msg.iButton;
	[[maybe_unused]] const std::u16string& identifier = event.msg.identifier;
	[[maybe_unused]] const std::u16string& userData = event.msg.userData;
	if (identifier == u"story_end") {
		auto* missionComponent = sender->GetComponent<MissionComponent>();

		if (missionComponent == nullptr) {
			return;
		}

		missionComponent->ForceProgressTaskType(969, 1, 1, false);
	}
}

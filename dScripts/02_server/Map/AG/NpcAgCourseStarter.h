#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NpcAgCourseStarter : public CppScripts::Script {
	void OnStartup(Entity* self) override;

	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;

	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);

	void OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event);

	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};

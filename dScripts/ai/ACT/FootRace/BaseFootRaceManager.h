#pragma once
#include "ActivityManager.h"
#include "CppScripts.h"
#include "ScriptMessages.h"

class BaseFootRaceManager : public ActivityManager {
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};

#pragma once
#include "ScriptMessages.h"
#include "SpawnPetBaseServer.h"

class SpawnGryphonServer : public SpawnPetBaseServer {
	void SetVariables(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

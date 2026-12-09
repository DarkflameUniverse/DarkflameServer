#pragma once
#include "ScriptMessages.h"
#include "BaseWavesGenericEnemy.h"

class WaveBossSpiderling : public BaseWavesGenericEnemy {
	uint32_t GetPoints() override { return 5000; }
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};

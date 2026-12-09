#pragma once
#include "ScriptMessages.h"
#include "BaseWavesGenericEnemy.h"

class WaveBossHammerling : public BaseWavesGenericEnemy {
	void OnStartup(Entity* self) override;
	uint32_t GetPoints() override { return 1000; }
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
};

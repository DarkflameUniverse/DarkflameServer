#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class MaestromExtracticatorServer : public CppScripts::Script {
public:
	void OnStartup(Entity* self);
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
	void CollectSample(Entity* self, LWOOBJID sampleObj);
	float PlayAnimAndReturnTime(Entity* self, std::string animID);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);

private:
	const std::string failAnim = "idle_maelstrom";
	const std::string collectAnim = "collect_maelstrom";
	const float defaultTime = 4.0f;
	const float destroyAfterNoSampleTime = 8.0f;
};

#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class TriggerGas : public CppScripts::Script {
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
	void OnOffCollisionPhantom(Entity* self, GameMessages::OffCollisionPhantom& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
private:
	std::string m_TimerName = "gasTriggerDamage";
	float m_Time = 3.0f;
	uint32_t m_MaelstromHelmet = 3068;
	uint32_t m_FogDamageSkill = 103;
};

#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NtDirtCloudServer : public CppScripts::Script
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg);

private:
	static std::map<std::string, std::vector<int32_t>> m_Missions;
};

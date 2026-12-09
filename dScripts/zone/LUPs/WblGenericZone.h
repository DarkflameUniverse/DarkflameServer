#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
class WblGenericZone : public CppScripts::Script
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
private:
	const LWOMAPID m_WblMainZone = 1600;
	const std::string m_WblAbortMsg = "AbortWBLZone";
};

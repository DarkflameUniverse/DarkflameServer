#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "ChooseYourDestinationNsToNt.h"
#include "BaseConsoleTeleportServer.h"

class NtConsoleTeleportServer : public CppScripts::Script, BaseConsoleTeleportServer
{
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnMessageBoxResponse(Entity* self, GameMessages::MessageBoxRespondEvent& event);
	void OnChoiceBoxResponse(Entity* self, GameMessages::ChoiceBoxRespondEvent& event);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);

private:
	int32_t m_ChoiceZoneID = 1800;
	std::string m_SpawnPoint = "NS_LW";
	std::u16string m_TeleportAnim = u"lup-teleport";
	std::u16string m_TeleportString = u"UI_TRAVEL_TO_CRUX_PRIME";
};

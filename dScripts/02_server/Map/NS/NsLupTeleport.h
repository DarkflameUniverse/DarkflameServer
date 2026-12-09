#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "ChooseYourDestinationNsToNt.h"
#include "BaseConsoleTeleportServer.h"
#include "Amf3.h"

class NsLupTeleport : public CppScripts::Script, ChooseYourDestinationNsToNt, BaseConsoleTeleportServer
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
	int32_t m_ChoiceZoneID = 1600;
	std::string m_SpawnPoint = "NS_LW";
	std::u16string m_TeleportAnim = u"lup-teleport";
	std::u16string m_TeleportString = u"UI_TRAVEL_TO_LUP_STATION";
	AMFArrayValue args = {};
};

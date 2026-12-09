#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "ChooseYourDestinationNsToNt.h"
#include "BaseConsoleTeleportServer.h"
#include "Amf3.h"

class NsLegoClubDoor : public CppScripts::Script, ChooseYourDestinationNsToNt, BaseConsoleTeleportServer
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
	int32_t m_ChoiceZoneID = 1700;
	std::string m_SpawnPoint = "NS_LEGO_Club";
	std::u16string m_TeleportAnim = u"lup-teleport";
	std::u16string m_TeleportString = u"ROCKET_TOOLTIP_USE_THE_GATEWAY_TO_TRAVEL_TO_LUP_WORLD";
	AMFArrayValue teleportArgs{};
};

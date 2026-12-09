#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "BaseConsoleTeleportServer.h"

class AmConsoleTeleportServer : public CppScripts::Script, BaseConsoleTeleportServer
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
	int32_t m_ChoiceZoneID = 1900;
	std::string m_SpawnPoint = "NS_LW";
	std::u16string m_TeleportAnim = u"nexus-teleport";
	std::u16string m_TeleportString = u"UI_TRAVEL_TO_NEXUS_TOWER";
	int32_t m_TeleportEffectID = 6478;
	std::vector<std::u16string> m_TeleportEffectTypes = { u"teleportRings", u"teleportBeam" };
};

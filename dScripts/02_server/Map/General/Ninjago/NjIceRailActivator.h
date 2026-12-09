#pragma once
#include "ScriptMessages.h"
#include "NjRailActivatorsServer.h"

class NjIceRailActivator : public NjRailActivatorsServer {
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnPlayerRailArrived(Entity* self, GameMessages::PlayerRailArrivedNotificationEvent& event);
private:
	std::u16string BreakpointVariable = u"BreakPoint";
	std::u16string BlockGroupVariable = u"BlockGroup";
	std::u16string IceBlockVariable = u"IceBlock";
};

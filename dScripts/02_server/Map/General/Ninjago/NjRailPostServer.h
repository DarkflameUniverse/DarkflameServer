#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class NjRailPostServer : public CppScripts::Script {
	void OnStartup(Entity* self) override;
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
private:
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);
	void OnQuickBuildNotifyState(Entity* self, GameMessages::RebuildNotifyStateEvent& event);
	Entity* GetRelatedRail(Entity* self);
	const std::u16string NetworkNotActiveVariable = u"NetworkNotActive";
	const std::u16string NotActiveVariable = u"NotActive";
	const std::u16string RailGroupVariable = u"RailGroup";
};

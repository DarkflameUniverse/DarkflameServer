#ifndef __NTNAOMIBREADCRUMBSERVER__H__
#define __NTNAOMIBREADCRUMBSERVER__H__

#include "CppScripts.h"
#include "ScriptMessages.h"

class NtNaomiBreadcrumbServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
};

#endif  //!__NTNAOMIBREADCRUMBSERVER__H__

#ifndef __NTBCSUBMITSERVER__H__
#define __NTBCSUBMITSERVER__H__

#include "CppScripts.h"
#include "ScriptMessages.h"

class NtBcSubmitServer : public virtual CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
};

#endif  //!__NTBCSUBMITSERVER__H__

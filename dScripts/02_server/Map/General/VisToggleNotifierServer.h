#ifndef __VISTOGGLENOTIFIERSERVER__H__
#define __VISTOGGLENOTIFIERSERVER__H__

#include "CppScripts.h"
#include "ScriptMessages.h"

class VisToggleNotifierServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
protected:
	void SetGameVariables(std::map<int32_t, std::string>& gameVariables) { m_GameVariables = gameVariables; }
private:
	std::map<int32_t, std::string> m_GameVariables;
};

#endif  //!__VISTOGGLENOTIFIERSERVER__H__

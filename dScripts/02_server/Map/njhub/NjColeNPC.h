#include "NjNPCMissionSpinjitzuServer.h"
#include "ScriptMessages.h"

class NjColeNPC : public NjNPCMissionSpinjitzuServer {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnEmoteReceived(Entity* self, GameMessages::EmoteReceived& msg);

	void OnMissionDialogueOK(Entity* self, GameMessages::MissionDialogueOKEvent& event);
};

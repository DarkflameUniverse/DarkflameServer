#ifndef OLDMANNPC_H
#define OLDMANNPC_H

#include "CppScripts.h"
#include "ScriptMessages.h"

class OldManNPC : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
};

#endif  //!OLDMANNPC_H

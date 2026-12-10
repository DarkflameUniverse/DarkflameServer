#ifndef GATERUSHGATESERVER_H
#define GATERUSHGATESERVER_H

#include "CppScripts.h"
#include "ScriptMessages.h"

// A gate of a gate rush: it tells the zone's race when it spawns (AddGate) and when it is smashed (RemoveGate)
class GateRushGateServer : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
};

#endif // GATERUSHGATESERVER_H

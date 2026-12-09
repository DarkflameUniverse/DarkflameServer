#ifndef VEHICLEDEATHTRIGGERWATERSERVER_H
#define VEHICLEDEATHTRIGGERWATERSERVER_H

#include "CppScripts.h"
#include "ScriptMessages.h"

class VehicleDeathTriggerWaterServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
};

#endif  //!VEHICLEDEATHTRIGGERWATERSERVER_H

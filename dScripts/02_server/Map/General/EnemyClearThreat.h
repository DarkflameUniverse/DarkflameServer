#ifndef ENEMYCLEARTHREAT_H
#define ENEMYCLEARTHREAT_H

#include "CppScripts.h"
#include "ScriptMessages.h"

class EnemyClearThreat : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg);
};

#endif  //!ENEMYCLEARTHREAT_H

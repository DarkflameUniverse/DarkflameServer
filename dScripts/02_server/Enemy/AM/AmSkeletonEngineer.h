#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"
#include "02_server/Enemy/General/EnemyNjBuff.h"

class AmSkeletonEngineer : public EnemyNjBuff
{
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnHit(Entity* self, GameMessages::OnHit& msg);
};

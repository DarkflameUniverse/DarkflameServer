#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

class BaseEnemyApe : virtual public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnDie(Entity* self, GameMessages::DieEvent& event);
	void OnSkillCast(Entity* self, GameMessages::CastSkill& msg);
	void OnHit(Entity* self, GameMessages::OnHit& msg);
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);
	void OnChildRemoved(Entity& self, GameMessages::ChildRemoved& msg);
private:
	static void StunApe(Entity* self, bool stunState);
};

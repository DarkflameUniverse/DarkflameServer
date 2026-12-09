#ifndef __LUCGENERICINTERACT__H__
#define __LUCGENERICINTERACT__H__

#include "LuaAIScript.h"
#include "ScriptMessages.h"

// L_LUP_generic_interact.lua: a Passive wanderer on the shared Lua AI that plays "interact" when used
class LupGenericInteract : public LuaAIScript {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);

	// Its Set table
	static const LuaAI::Settings& Settings();
};

#endif  //!__LUCGENERICINTERACT__H__

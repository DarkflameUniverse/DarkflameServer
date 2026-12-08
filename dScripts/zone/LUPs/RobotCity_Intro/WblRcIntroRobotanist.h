#pragma once
#include "LuaAIScript.h"

// WBL_RCIntro_Robotanist.lua (the lawnbot of the Robot City intro LUP): a Neutral wanderer on the shared Lua AI. Its
// onTemplateHit and onTemplateDie are commented out in the original.
class WblRcIntroRobotanist final : public LuaAIScript {
public:
	void OnStartup(Entity* self) override;

	// Its Set table
	static const LuaAI::Settings& Settings();
};

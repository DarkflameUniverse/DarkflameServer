#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

namespace GameMessages {
	struct GetActiveSkillLoadLevel;
}

/**
 * The Castle Defense prototype's catapult (LOT 16641, PROTO Catapult): a projectile launcher whose player sits 12
 * units behind it with a 78 degree camera. A player who has built five walls since their last super shot fires the
 * super shot (its skill load out's second level), else the normal shot (the first); firing the super shot starts
 * their count again.
 */
class CastleDefenseCannonServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnStartup(Entity* self) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	void OnGetActiveSkillLoadLevel(Entity* self, GameMessages::GetActiveSkillLoadLevel& msg);
	// The user's client fired (superShotCheck)
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);

	static constexpr int32_t NormalLoadout = 1;
	static constexpr int32_t SuperLoadout = 2;
	// Where the user sits and the camera's field of view
	static constexpr float PlayerOffsetZ = -12.0f;
	static constexpr float CameraFOV = 78.0f;

	// The user's super shot count, from the zone control object (0 without a Castle Defense game)
	static int32_t GetSuperShotCount(LWOOBJID player);
};

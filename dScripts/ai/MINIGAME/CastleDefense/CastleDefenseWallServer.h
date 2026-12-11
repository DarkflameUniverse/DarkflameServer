#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

/**
 * A Castle Defense prototype wall (LOTs 17002-17011): joins its team's group from an integer team setting, tells the
 * zone control object who built it (a step toward their super shot), shows its damage and is rebuilt on the zone
 * control object's Rebuild.
 */
class CastleDefenseWallServer : public CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnStartup(Entity* self) override;
	void OnQuickBuildComplete(Entity* self, Entity* target) override;
	void OnHitOrHealResult(Entity* self, GameMessages::HitOrHealResult& msg);
	void OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event);

	// Health when the object has none to read
	static constexpr int32_t DefaultHealth = 5;
	// The damage effect
	static constexpr int32_t DamageEffectID = 9223;
};

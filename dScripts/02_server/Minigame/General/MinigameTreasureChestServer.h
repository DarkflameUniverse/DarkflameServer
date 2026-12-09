#pragma once
#include "ScriptMessages.h"
#include "ActivityManager.h"

// L_MINIGAME_TREASURE_CHEST_SERVER: the reward chest of the Nimbus Station waves (12423), the Frakjaw chest (16486)
// and the Fire Temple's Garmadon chest (16842). The first use opens it for everyone (bUsed): the user's whole team
// gets the activity's rewards for the team's size, and the zone control hears Survival_Update. The server never
// removes it; the client plays its death and hides it itself unless it StaysInWorld.
class MinigameTreasureChestServer : public ActivityManager {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnUse(Entity* self, GameMessages::RequestUseEvent& event);
	// onDoCalculateActivityRating: the size of the player's team, 1 alone
	uint32_t CalculateActivityRating(Entity* self, LWOOBJID playerID) override;
	// Who DistributeActivityRewards{ bUseTeam = true } rewards: the user's team members in this world, or the user
	static std::vector<Entity*> Rewarded(Entity* user);
};

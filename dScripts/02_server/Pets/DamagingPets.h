#pragma once
#include "CppScripts.h"
#include "ScriptMessages.h"

/**
 * Information about pets regarding which effect to play when a skill is cast
 */
struct PetInfo {
	const std::vector<uint32_t> effect;
	const std::string skill;
};

class DamagingPets : public CppScripts::Script {
public:
	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
	void OnNotifyPetTamingMinigame(Entity* self, GameMessages::NotifyPetTamingMinigameEvent& event);
	void OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg);
	void OnPlayerLoaded(Entity* self, GameMessages::PlayerLoadedEvent& event);
private:
	static void MakeUntamable(Entity* self);
	static PetInfo GetPetInfo(Entity* self);
	static void ClearEffects(Entity* self);
	static const std::map<LOT, PetInfo> petInfo;
};

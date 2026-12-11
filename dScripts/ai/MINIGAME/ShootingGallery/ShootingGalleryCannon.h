#pragma once

#include "ScriptMessages.h"
#include "GameMessages.h"
#include "ActivityManager.h"
#include "ShootingGalleryTypes.h"

#include <map>
#include <optional>

/**
 * A shooting gallery cannon: SG_CANNON.lua, line for line. A gallery gives it its zone's constants and its
 * targetSettings, and may change what a target at the end of its path does; the rest (waves, spawning, scoring,
 * streaks, the super charge, reward models, the end of the game) is shared. Each function names the Lua function it
 * comes from.
 *
 * The Lua's notifications from the zone control (ActivityStateChangeRequest, MessageBoxRespond, ObjectLoaded) come in
 * through the Notify* functions, which the gallery's zone script (ShootingGalleryZone) calls.
 */
class ShootingGalleryCannon : public ActivityManager {
public:
	// The gallery's zone CONSTANTS
	virtual const ShootingGallery::Constants& GetConstants() const = 0;
	// targetSettings: the spawn table
	virtual ShootingGallery::SpawnTable TargetSettings() const = 0;

	void OnStartup(Entity* self) override;
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnShootingGalleryFire(Entity& self, GameMessages::ShootingGalleryFireEvent& event);
	void OnActivityTimerUpdate(Entity* self, const std::string& name, float_t timeRemaining, float_t elapsedTime) override;
	void OnActivityTimerDone(Entity* self, const std::string& name) override;
	void OnActivityNotify(Entity* self, GameMessages::ActivityNotify& msg);
	void OnRequestActivityExit(Entity* self, GameMessages::RequestActivityExitEvent& event);
	void OnNotifyObject(Entity* self, GameMessages::NotifyObjectEvent& event);

	// RequestActivityEnter{bStart = false, userID} (the zone's enterCannon): the activity takes the player, then
	// onRequestActivityEnter
	void RequestActivityEnter(Entity* self, Entity* player);
	// notifyActivityStateChangeRequest (from the zone control)
	void NotifyActivityStateChangeRequest(Entity* self, int32_t iNumValue1);
	// notifyMessageBoxRespond (from the zone control)
	void NotifyMessageBoxRespond(Entity* self, Entity* sender, int32_t iButton, const std::u16string& identifier);
	// notifyObjectLoaded (from the zone control)
	void NotifyObjectLoaded(Entity* self, LWOOBJID objectID, LOT templateID);

	// ActivityStop to the player as live sent it: bUserCancel always false (the Lua's ActivityStop names the field
	// bUserCanceled, so the message never carried it)
	static void SendActivityStop(LWOOBJID cannonID, const SystemAddress& player, bool bExit);

	// ActivityExit to the player: the activity letting them go after the script's onRequestActivityExit, as live
	// (the client leaves the cannon's camera, input and UI)
	static void SendActivityExit(LWOOBJID cannonID, const SystemAddress& player);

	// onDoCalculateActivityRating: the last game's score
	uint32_t CalculateActivityRating(Entity* self, LWOOBJID playerID) override;

	// The cannon's script state: the Lua's script globals (spawns, SPAWN_DATA, LOCALS, PLAYER_SCORE, EFFECTS,
	// m_totalScore) and its SetVar vars
	struct State {
		ShootingGallery::SpawnTable spawns{};
		std::map<uint32_t, ShootingGallery::SpawnData> SPAWN_DATA{};
		std::vector<int32_t> PLAYER_SCORE{};
		std::vector<LWOOBJID> EFFECTS{};
		std::vector<LWOOBJID> ACTORS{};
		int32_t m_totalScore = 0;
		// g_const.FIRST_WAVE_START_TIME, which DoGameStartup raises to 1
		float FIRST_WAVE_START_TIME = 0.0f;

		// LOCALS
		uint32_t SpawnNum = 0;
		uint32_t CurSpawnNum = 0;
		uint32_t ThisWave = 0;
		bool GameStarted = false;
		LWOOBJID activityPlayer = LWOOBJID_EMPTY;
		std::map<uint32_t, LWOOBJID> spawnObject{};

		// self:SetVar
		float TIME_LIMIT = 0.0f;
		uint32_t ImpactSkillID = 0;
		int32_t m_shotsFired = 0;
		int32_t m_maxStreak = 0;
		int32_t m_misses = 0;
		int32_t m_curStreak = 0;
		float Current_Super_Charged_Time = 0.0f;
		int32_t StreakBonus = 0;
		std::optional<int32_t> LastSuperTotal{};
		LOT currentReward = LOT_NULL;
		std::vector<LOT> rewards{ LOT_NULL };
		int32_t Mym_totalScore = 0;
		bool Super_Charge_Active = false;
		bool Super_Charge_Paused = false;
		uint32_t Matrix = 1;
		bool bInit = false;
		bool WaveStatus = false;
		uint32_t ThisWaveVar = 0;
		bool Started = false;
		bool firstTimeDone = false;
		std::vector<LWOOBJID> CannonBallKills{};
		bool friendly_hit = false;
		std::optional<std::string> lastRandomPath{};
		int32_t NumberOfCharges = 0;
		// The last target that reached its path's end with a score taken off (Avant Gardens' cannon)
		LWOOBJID lastEscapeID = LWOOBJID_EMPTY;
	};
	State& GetState(const Entity* self);

protected:
	// onNotifyObject: FinishedPath from a target at the end of its path
	virtual void OnTargetFinishedPath(Entity* self, Entity* target);

	// checkSpawn: a target that respawns has its next one spawned, while its wave runs
	void CheckSpawn(Entity* self, Entity* target);

	// The player in the activity (getActivityUser), or nullptr
	Entity* GetActivityUser(const Entity* self) const;
	// getObjectByName("activityPlayer")
	Entity* GetActivityPlayer(Entity* self);

private:
	void ResetVars(Entity* self);
	void PlaySceneAnimation(Entity* self, const std::string& anim, bool bPlayCannon, bool bPlayPlayer, bool bMustPlay = false);
	void PlaySceneEffect(Entity* self, const std::u16string& effectName);
	void ToggleSuperCharge(Entity* self, bool enable);
	void TimerToggle(Entity* self, bool bStart = false);
	void PauseChargeCannon(Entity* self);
	void StartChargedCannon(Entity* self, std::optional<float> optionalTime = std::nullopt);
	void UpdateStreak(Entity* self);
	void RegisterHit(Entity* self, Entity* target, LOT shotType);
	void UpdateMissionTaskKill(Entity* self, Entity* target);
	void SpawnNewModel(Entity* self);
	void StartGame(Entity* self);
	void StopGame(Entity* self, bool bCanceling);
	void AwardModels(const std::vector<LOT>& rewards, Entity* player);
	void DisplayWaveNumberToPlayer(Entity* self, uint32_t waveNum);
	void ShowSummaryDialog(Entity* self, int32_t shots, int32_t kills, int32_t streak);
	void RecordPlayerWaveScore(Entity* self);
	static void RemovePlayerFromZone(Entity* player);
	void DoGameStartup(Entity* self);
	void SpawnedChildLoaded(Entity* self, Entity* child);
	bool IsValidActor(LOT templateID) const;
	bool IsValidEffect(LOT templateID) const;
	void DoGameShutdown(Entity* self);
	std::optional<std::string> GetRandomPath(Entity* self, const ShootingGallery::Spawn& spawn, const std::optional<std::string>& lastPath);
	void SpawnObject(uint32_t num, ShootingGallery::Spawn& spawn, Entity* self, bool bSpawnNow);
	void DestroyAllSpawns(Entity* self);
	ShootingGallery::SpawnData* GetLatestSpawnDataByTemplate(Entity* self, LOT templateID);
	void DoSpawn(Entity* self, uint32_t spawnNum);

	// The engine side of a few of the Lua's messages
	void SetShootingGalleryParams(Entity* self, float cooldown, float timeLimit);
	void RequestActivitySummaryLeaderboardData(Entity* self);
	void ActivityStop(Entity* self, Entity* player, bool bExit, bool bUserCanceled);
	void ActivityPause(Entity* self, Entity* player, bool bPause);

	std::map<LWOOBJID, State> m_States{};
};

#pragma once
#include "ScriptMessages.h"
#include "KillCounterUtil.h"

// L_BSPINNERS_VOL.lua and L_DSPINNERS_VOL.lua: the Fire Temple's Blade Spinners and Dart Spinners room volumes, kill
// counters that, once all the room's enemies are dead, play a cinematic for each player in the volume and 2 s later
// activate the spawner network of the rail quick build out of the room
class SpinnersVol : public KillCounterUtil {
public:
	SpinnersVol(const std::string& targetNetwork, const std::u16string& targetCine, const std::string& timerName)
		: m_TargetNetwork(targetNetwork), m_TargetCine(targetCine), m_TimerName(timerName) {}
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnTimerDone(Entity* self, GameMessages::TimerDone& msg);
protected:
	void ProcessEvent(Entity* self, bool upperLimitReached) override;
private:
	std::string m_TargetNetwork;
	std::u16string m_TargetCine;
	std::string m_TimerName;
};

// L_BSPINNERS_VOL.lua
class BSpinnersVol : public SpinnersVol {
public:
	BSpinnersVol() : SpinnersVol("BladeSpinners_IRail", u"PopUpBlades_IRail_QBSpawn", "SpawnIceRail") {}
};

// L_DSPINNERS_VOL.lua
class DSpinnersVol : public SpinnersVol {
public:
	DSpinnersVol() : SpinnersVol("DartSpinEarthRail", u"3Tier_EarthRailSpawn", "SpawnEarthRail") {}
};

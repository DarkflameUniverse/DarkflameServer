#pragma once
#include "CppScripts.h"
#include "RacingMessages.h"

// RACE_MISSILE_POWERUP_SERVER and RACE_LANDMINE_POWERUP_SERVER: a race car weapon pickup answers how many casts its
// weapon gives (missiles 2, landmines 3)
class RaceWeaponPowerupServer : public CppScripts::Script {
public:
	explicit RaceWeaponPowerupServer(const int32_t timesCanCast) : m_TimesCanCast{ timesCanCast } {}
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnVehicleGetWeaponPowerupStats(Entity* self, GameMessages::VehicleGetWeaponPowerupStats& msg);
	int32_t GetTimesCanCast() const { return m_TimesCanCast; }

private:
	int32_t m_TimesCanCast;
};

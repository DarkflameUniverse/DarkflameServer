#include "RaceWeaponPowerupServer.h"

void RaceWeaponPowerupServer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&RaceWeaponPowerupServer::OnVehicleGetWeaponPowerupStats>();
}

void RaceWeaponPowerupServer::OnVehicleGetWeaponPowerupStats(Entity* self, GameMessages::VehicleGetWeaponPowerupStats& msg) {
	msg.iTimesCanCast = m_TimesCanCast;
}

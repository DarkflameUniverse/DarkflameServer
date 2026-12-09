#ifndef RACEIMAGINATIONSERVER_H
#define RACEIMAGINATIONSERVER_H

#include "CppScripts.h"
#include "ScriptMessages.h"

class RaceImaginationServer : public virtual CppScripts::Script {
public:
	void RegisterMessages(CppScripts::ScriptRegistrar& registrar) override;
	void OnZoneLoadedInfo(Entity* self, GameMessages::ZoneLoadedInfo& msg);
};

#endif  //!RACEIMAGINATIONSERVER_H

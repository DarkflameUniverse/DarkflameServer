#ifndef GATERUSHSERVER_H
#define GATERUSHSERVER_H

#include "CppScripts.h"
#include "RaceImaginationServer.h"

// The gate rush test zones' control object: configures the race as the zone's racing control objects do, with the
// gates to collect instead of laps
class GateRushServer : public RaceImaginationServer {
public:
	explicit GateRushServer(const int32_t activityID) : m_ActivityID{ activityID } {}
	void OnStartup(Entity* self) override;

private:
	const int32_t m_ActivityID;
};

#endif // GATERUSHSERVER_H

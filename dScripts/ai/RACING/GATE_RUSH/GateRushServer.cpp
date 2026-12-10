#include "GateRushServer.h"

#include "Entity.h"
#include "GameMessages.h"

void GateRushServer::OnStartup(Entity* self) {
	GameMessages::ConfigureRacingControl config;
	auto& raceSet = config.racingSettings;

	raceSet.Insert<int32_t>(u"Minimum_Players_to_Start", 1);
	raceSet.Insert<int32_t>(u"Minimum_Players_for_Group_Achievments", 1);

	raceSet.Insert<int32_t>(u"Car_Object", 7703);
	raceSet.Insert<std::u16string>(u"Race_PathName", u"MainPath");
	raceSet.Insert<int32_t>(u"Number_of_Gates", 9);
	raceSet.Insert<int32_t>(u"activityID", m_ActivityID);

	raceSet.Insert<int32_t>(u"Place_1", 100);
	raceSet.Insert<int32_t>(u"Place_2", 90);
	raceSet.Insert<int32_t>(u"Place_3", 80);
	raceSet.Insert<int32_t>(u"Place_4", 70);
	raceSet.Insert<int32_t>(u"Place_5", 60);
	raceSet.Insert<int32_t>(u"Place_6", 50);

	raceSet.Insert<int32_t>(u"Num_of_Players_1", 15);
	raceSet.Insert<int32_t>(u"Num_of_Players_2", 25);
	raceSet.Insert<int32_t>(u"Num_of_Players_3", 50);
	raceSet.Insert<int32_t>(u"Num_of_Players_4", 85);
	raceSet.Insert<int32_t>(u"Num_of_Players_5", 90);
	raceSet.Insert<int32_t>(u"Num_of_Players_6", 100);

	raceSet.Insert<int32_t>(u"Number_of_Spawn_Groups", 1);
	raceSet.Insert<int32_t>(u"Red_Spawners", 4847);
	raceSet.Insert<int32_t>(u"Blue_Spawners", 4848);
	raceSet.Insert<int32_t>(u"Blue_Flag", 4850);
	raceSet.Insert<int32_t>(u"Red_Flag", 4851);
	raceSet.Insert<int32_t>(u"Red_Point", 4846);
	raceSet.Insert<int32_t>(u"Blue_Point", 4845);
	raceSet.Insert<int32_t>(u"Red_Mark", 4844);
	raceSet.Insert<int32_t>(u"Blue_Mark", 4843);

	config.Send(self->GetObjectID());
}

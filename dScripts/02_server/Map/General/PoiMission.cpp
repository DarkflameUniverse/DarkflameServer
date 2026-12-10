#include "PoiMission.h"

#include "Entity.h"
#include "GeneralUtils.h"
#include "MissionComponent.h"
#include "MissionMessages.h"
#include "eMissionTaskType.h"

void PoiMission::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&PoiMission::OnCollisionPhantom>();
}

void PoiMission::OnCollisionPhantom(Entity* self, GameMessages::CollisionPhantom& msg) {
	if (!msg.other) return;
	const auto& poi = self->GetVar<std::u16string>(u"POI");
	if (poi.empty()) return;

	auto* const missionComponent = msg.other->GetComponent<MissionComponent>();
	if (missionComponent) missionComponent->Progress(eMissionTaskType::EXPLORE, 0, 0, GeneralUtils::UTF16ToWTF8(poi));
}

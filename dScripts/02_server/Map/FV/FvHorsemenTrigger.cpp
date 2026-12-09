#include "FvHorsemenTrigger.h"
#include "GeneralUtils.h"
#include "EntityManager.h"
#include "MissionComponent.h"

void FvHorsemenTrigger::OnStartup(Entity* self) {
	self->SetProximityRadius(40, "horsemenTrigger");

	self->SetVar<std::vector<LWOOBJID>>(u"players", {});
}

void FvHorsemenTrigger::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&FvHorsemenTrigger::OnProximityUpdate>();
	registrar.Register<&FvHorsemenTrigger::OnFireEventServerSide>();
}

void FvHorsemenTrigger::OnProximityUpdate(Entity* self, GameMessages::ProximityUpdate& msg) {
	[[maybe_unused]] Entity* entering = msg.other;
	[[maybe_unused]] std::string name = msg.name;
	[[maybe_unused]] std::string status = msg.status;
	if (name != "horsemenTrigger" || !entering->IsPlayer()) {
		return;
	}

	auto players = self->GetVar<std::vector<LWOOBJID>>(u"players");

	const auto& iter = std::find(players.begin(), players.end(), entering->GetObjectID());

	if (status == "ENTER" && iter == players.end()) {
		players.push_back(entering->GetObjectID());
	} else if (status == "LEAVE" && iter != players.end()) {
		players.erase(iter);
	}

	self->SetVar<std::vector<LWOOBJID>>(u"players", players);
}

void
FvHorsemenTrigger::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	auto players = self->GetVar<std::vector<LWOOBJID>>(u"players");

	if (args == "HorsemenDeath") {
		for (const auto& playerId : self->GetVar<std::vector<LWOOBJID>>(u"players")) {
			auto* player = Game::entityManager->GetEntity(playerId);

			if (player == nullptr) {
				continue;
			}

			auto* missionComponent = player->GetComponent<MissionComponent>();

			if (missionComponent == nullptr) {
				continue;
			}

			for (const auto missionId : m_Missions) {
				missionComponent->ForceProgressTaskType(missionId, 1, 1);
			}
		}
	}
}

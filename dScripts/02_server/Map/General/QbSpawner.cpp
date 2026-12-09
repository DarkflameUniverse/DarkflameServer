#include "QbSpawner.h"
#include "EntityManager.h"
#include "GeneralUtils.h"
#include "BaseCombatAIComponent.h"
#include "EntityInfo.h"
#include "MovementAIComponent.h"

void QbSpawner::OnStartup(Entity* self) {
	auto mobNum = self->GetVar<int>(u"mobNum");
	auto spawnDist = self->GetVar<float>(u"spawnDist");
	auto mobTemplate = self->GetVar<LWOOBJID>(u"mobTemplate");
	auto spawnTime = self->GetVar<float>(u"spawnTime");

	if (!mobNum) self->SetVar<int>(u"mobNum", m_DefaultMobNum);
	if (!spawnDist) self->SetVar<float>(u"spawnDist", m_DefaultSpawnDist);
	if (!mobTemplate) self->SetVar<LWOOBJID>(u"mobTemplate", m_DefaultMobTemplate);
	if (!spawnTime) self->SetVar<float>(u"spawnTime", m_DefaultSpawnTime);

	// go ahead and setup the mob table here
	std::vector<LWOOBJID> mobTable;
	mobTable.assign(self->GetVar<int>(u"mobNum"), LWOOBJID_EMPTY);

	self->SetVar<std::vector<LWOOBJID>>(u"mobTable", mobTable);
}

void QbSpawner::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&QbSpawner::OnFireEventServerSide>();
	registrar.Register<&QbSpawner::OnTimerDone>();
	registrar.Register<&QbSpawner::OnChildLoaded>();
}

void QbSpawner::OnFireEventServerSide(Entity* self, GameMessages::FireEventServerSideEvent& event) {
	[[maybe_unused]] Entity* sender = event.sender;
	[[maybe_unused]] std::string args = GeneralUtils::UTF16ToWTF8(event.msg.args);
	[[maybe_unused]] int32_t param1 = event.msg.param1;
	[[maybe_unused]] int32_t param2 = event.msg.param2;
	[[maybe_unused]] int32_t param3 = event.msg.param3;
	auto gateObjID = sender->GetObjectID();
	if (!gateObjID) return;
	if (args == "spawnMobs") {
		self->SetVar(u"gateObj", gateObjID);
		auto spawnTime = self->GetVar<float>(u"spawnTime");
		self->AddTimer("SpawnMobEnemies", spawnTime);
	}
}

void QbSpawner::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	if (timerName == "SpawnMobEnemies") {
		auto mobTable = self->GetVar<std::vector<LWOOBJID>>(u"mobTable");

		auto spawnDist = self->GetVar<float>(u"spawnDist");
		auto mobTemplate = self->GetVar<LWOOBJID>(u"mobTemplate");

		auto gateObjID = self->GetVar<LWOOBJID>(u"gateObj");
		if (!gateObjID) return;

		auto* gate = Game::entityManager->GetEntity(gateObjID);
		if (!gate) return;

		auto oPos = gate->GetPosition();
		auto oDir = QuatUtils::Forward(gate->GetRotation());
		NiPoint3 newPos(
			oPos.x + (oDir.x * spawnDist),
			oPos.y,
			oPos.z + (oDir.z * spawnDist)
		);
		auto newRot = QuatUtils::LookAt(newPos, oPos);

		for (int i = 0; i < mobTable.size(); i++) {
			int posOffset = -10;
			if (mobTable[i] == LWOOBJID_EMPTY) {
				posOffset = posOffset + 5 * i;
				auto newOffset = newPos;
				newOffset.z = newOffset.z + posOffset;

				EntityInfo info{};
				info.lot = mobTemplate;
				info.pos = newOffset;
				info.rot = newRot;
				info.spawnerID = self->GetObjectID();
				info.spawnerNodeID = 0;
				info.settings.Insert<bool>(u"no_timed_spawn", true);
				info.settings.Insert<float>(u"aggroRadius", 70);
				info.settings.Insert<float>(u"softtetherRadius", 80);
				info.settings.Insert<float>(u"tetherRadius", 90);
				info.settings.Insert<float>(u"wanderRadius", 5);
				info.settings.Insert<int>(u"mobTableLoc", i);

				auto* child = Game::entityManager->CreateEntity(info, nullptr, self);
				Game::entityManager->ConstructEntity(child);
			} else {
				auto* mob = Game::entityManager->GetEntity(mobTable[i]);
				AggroTargetObject(self, mob);
			}
		}

	}
}

void QbSpawner::OnChildLoaded(Entity& self, GameMessages::ChildLoaded& msg) {
	[[maybe_unused]] GameMessages::ChildLoaded& childLoaded = msg;
	auto* const child = Game::entityManager->GetEntity(childLoaded.childID);
	if (!child) return;

	auto mobTable = self.GetVar<std::vector<LWOOBJID>>(u"mobTable");
	auto tableLoc = child->GetVar<int>(u"mobTableLoc");

	mobTable[tableLoc] = child->GetObjectID();
	self.SetVar<std::vector<LWOOBJID>>(u"mobTable", mobTable);

	AggroTargetObject(&self, child);

	const auto selfID = self.GetObjectID();

	child->AddDieCallback([this, selfID, child]() {
		auto* self = Game::entityManager->GetEntity(selfID);
		HandleChildRemoved(self, child);
		}
	);
}

void QbSpawner::HandleChildRemoved(Entity* self, Entity* child) {
	auto mobTable = self->GetVar<std::vector<LWOOBJID>>(u"mobTable");
	auto tableLoc = child->GetVar<int>(u"mobTableLoc");

	mobTable[tableLoc] = LWOOBJID_EMPTY;
	self->SetVar<std::vector<LWOOBJID>>(u"mobTable", mobTable);
}

void QbSpawner::AggroTargetObject(Entity* self, Entity* enemy) {
	auto* baseCombatAIComponent = enemy->GetComponent<BaseCombatAIComponent>();
	if (!baseCombatAIComponent) return;

	auto gateObjID = self->GetVar<LWOOBJID>(u"gateObj");
	if (gateObjID) {
		auto* gate = Game::entityManager->GetEntity(gateObjID);
		if (gate) {
			auto* movementAIComponent = enemy->GetComponent<MovementAIComponent>();
			if (movementAIComponent) movementAIComponent->SetDestination(gate->GetPosition());
			baseCombatAIComponent->Taunt(gateObjID, 1000);
		}
	}

	auto playerObjID = self->GetVar<LWOOBJID>(u"player");
	if (playerObjID) {
		baseCombatAIComponent->Taunt(playerObjID, 100);
	}

}

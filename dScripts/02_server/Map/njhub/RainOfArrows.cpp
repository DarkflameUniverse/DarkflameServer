#include "RainOfArrows.h"
#include "EntityManager.h"
#include "SkillComponent.h"
#include "EntityInfo.h"
#include "GameMessages.h"
#include "EffectsMessages.h"

void RainOfArrows::OnStartup(Entity* self) {

}

void RainOfArrows::OnQuickBuildComplete(Entity* self, Entity* target) {
	auto myPos = self->GetPosition();
	auto myRot = self->GetRotation();

	EntityInfo info;
	info.lot = m_ArrowFXObject;
	info.pos = myPos;
	info.rot = myRot;
	info.spawnerID = self->GetObjectID();

	auto* entity = Game::entityManager->CreateEntity(info);

	Game::entityManager->ConstructEntity(entity);

	self->SetVar<LWOOBJID>(u"ChildFX", entity->GetObjectID());
	self->SetVar<LWOOBJID>(u"playerID", target->GetObjectID());

	self->AddTimer("ArrowsIncoming", m_ArrowDelay);
	self->AddTimer("PlayArrowSound", m_ArrowDelay - 4);
}

void RainOfArrows::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&RainOfArrows::OnTimerDone>();
}

void RainOfArrows::OnTimerDone(Entity* self, GameMessages::TimerDone& msg) {
	[[maybe_unused]] std::string timerName = msg.name;
	auto* child = Game::entityManager->GetEntity(
		self->GetVar<LWOOBJID>(u"ChildFX")
	);

	auto* player = Game::entityManager->GetEntity(
		self->GetVar<LWOOBJID>(u"playerID")
	);

	if (timerName == "ArrowsIncoming") {
		if (child == nullptr) {
			return;
		}

		auto* skillComponent = child->GetComponent<SkillComponent>();

		if (skillComponent == nullptr) {
			return;
		}

		skillComponent->CalculateBehavior(
			m_ArrowSkill,
			m_ArrowBehavior,
			LWOOBJID_EMPTY,
			true,
			false,
			player != nullptr ? player->GetObjectID() : LWOOBJID_EMPTY
		);

		self->AddTimer("FireSkill", 0.7f);
	} else if (timerName == "PlayArrowSound") {
		GameMessages::PlayNDAudioEmitter(self->GetObjectID(), m_ArrowsGUID).Send(UNASSIGNED_SYSTEM_ADDRESS);
	} else if (timerName == "FireSkill") {
		if (child != nullptr) {
			child->Smash();
		}

		self->Smash(player != nullptr ? player->GetObjectID() : LWOOBJID_EMPTY);
	}
}

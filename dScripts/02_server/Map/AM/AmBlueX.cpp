#include "AmBlueX.h"
#include "FlagComponent.h"
#include "SkillComponent.h"
#include "EntityManager.h"
#include "EntityInfo.h"
#include "Character.h"

void AmBlueX::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&AmBlueX::OnUse>();
	registrar.Register<&AmBlueX::OnSkillEventFired>();
}

void AmBlueX::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	[[maybe_unused]] Entity* user = event.user;
	auto* skillComponent = user->GetComponent<SkillComponent>();
	if (skillComponent != nullptr) {
		skillComponent->CalculateBehavior(m_SwordSkill, m_SwordBehavior, self->GetObjectID());
	}
}

void AmBlueX::OnSkillEventFired(Entity* self, GameMessages::SkillEventFired& msg) {
	[[maybe_unused]] Entity* caster = msg.caster;
	[[maybe_unused]] const std::string& message = msg.message;
	if (message == "FireDukesStrike") {
		self->SetNetworkVar<bool>(m_XUsedVariable, true);
		self->SetNetworkVar<bool>(m_StartEffectVariable, true);

		auto* const flagComponent = caster->GetComponent<FlagComponent>();
		if (flagComponent != nullptr) {
			flagComponent->SetFlag(self->GetVar<int32_t>(m_FlagVariable), true);
		}

		EntityInfo info{};
		info.lot = m_FXObject;
		info.pos = self->GetPosition();
		info.rot = self->GetRotation();
		info.spawnerID = self->GetObjectID();

		auto* fxObject = Game::entityManager->CreateEntity(info, nullptr, self);
		Game::entityManager->ConstructEntity(fxObject);

		auto fxObjectID = fxObject->GetObjectID();
		auto playerID = caster->GetObjectID();

		// Add a callback for the bomb to explode
		self->AddCallbackTimer(m_BombTime, [this, self, fxObjectID, playerID]() {
			auto* fxObject = Game::entityManager->GetEntity(fxObjectID);
			auto* player = Game::entityManager->GetEntity(playerID);
			auto* skillComponent = self->GetComponent<SkillComponent>();

			if (skillComponent == nullptr)
				return;

			// Cast the skill that destroys the object
			if (player != nullptr) {
				skillComponent->CalculateBehavior(m_AOESkill, m_AOEBehavior, LWOOBJID_EMPTY, false, false, playerID);
			} else {
				skillComponent->CalculateBehavior(m_AOESkill, m_AOEBehavior, LWOOBJID_EMPTY);
			}

			fxObject->Smash();
			self->Smash();
			});
	}
}

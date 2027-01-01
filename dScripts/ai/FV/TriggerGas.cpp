#include "TriggerGas.h"

#include <algorithm>

#include "InventoryComponent.h"
#include "SkillComponent.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Logger.h"


void TriggerGas::OnStartup(Entity* self) {
	self->AddTimer(this->m_TimerName, this->m_Time);
}

void TriggerGas::OnCollisionPhantom(Entity* self, Entity* target) {
	if (!target->IsPlayer()) return;
	auto players = self->GetVar<std::vector<LWOOBJID>>(u"players");
	players.push_back(target->GetObjectID());
	self->SetVar(u"players", players);
}

void TriggerGas::OnOffCollisionPhantom(Entity* self, Entity* target) {
	auto players = self->GetVar<std::vector<LWOOBJID>>(u"players");
	if (!target->IsPlayer() || players.empty()) return;
	const auto position = std::ranges::find(players, target->GetObjectID());
	if (position != players.end()) players.erase(position);
	self->SetVar(u"players", players);
}

void TriggerGas::OnTimerDone(Entity* self, std::string timerName) {
	if (timerName != this->m_TimerName) return;
	auto players = self->GetVar<std::vector<LWOOBJID>>(u"players");
	std::erase_if(players, [](const LWOOBJID playerID) {
		const auto* const player = Game::entityManager->GetEntity(playerID);
		return !player || player->GetIsDead();
		});
	for (const auto playerID : players) {
		auto* const player = Game::entityManager->GetEntity(playerID);
		if (!player) continue;
		auto inventoryComponent = player->GetComponent<InventoryComponent>();
		if (inventoryComponent) {
			if (!inventoryComponent->IsEquipped(this->m_MaelstromHelmet)) {
				auto* skillComponent = self->GetComponent<SkillComponent>();
				if (skillComponent) {
					skillComponent->CastSkill(this->m_FogDamageSkill, player->GetObjectID());
				}
			}
		}
	}
	self->SetVar(u"players", players);
	self->AddTimer(this->m_TimerName, this->m_Time);
}


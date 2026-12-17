#include "DLUVanityZoneTransfer.h"
#include "Character.h"
#include "CharacterComponent.h"
#include "CombatMessages.h"
#include "EffectsMessages.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "GeneralUtils.h"
#include "ObjectMessages.h"
#include "RenderComponent.h"
#include "eStateChangeType.h"
#include "eTerminateType.h"

namespace {
	void SetStunned(Entity& player, const eStateChangeType type) {
		GameMessages::SetStunned stun;
		stun.target = player.GetObjectID();
		stun.StateChangeType = type;
		stun.Originator = player.GetObjectID();
		stun.bCantAttack = true;
		stun.bCantEquip = true;
		stun.bCantInteract = true;
		stun.bCantJump = true;
		stun.bCantMove = true;
		stun.bCantTurn = true;
		stun.bCantUseItem = true;
		stun.Send(player.GetSystemAddress());
	}
}

void DLUVanityZoneTransfer::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	registrar.Register<&DLUVanityZoneTransfer::OnUse>();
}

LWOMAPID DLUVanityZoneTransfer::GetTransferZone(const Entity& self) {
	auto zone = self.GetVarAsString(u"zoneID");
	if (zone.empty()) zone = self.GetVarAsString(u"transferZoneID");
	return GeneralUtils::TryParse<LWOMAPID>(zone).value_or(0);
}

void DLUVanityZoneTransfer::OnUse(Entity* self, GameMessages::RequestUseEvent& event) {
	auto* const player = event.user;
	if (!player) return;

	// The use ends here, so the object can be used again (if the transfer fails, or by another player)
	GameMessages::TerminateInteraction(player->GetObjectID(), eTerminateType::FROM_INTERACTION, self->GetObjectID()).Send(UNASSIGNED_SYSTEM_ADDRESS);
	if (GetTransferZone(*self) == 0 || !player->GetComponent<CharacterComponent>()) return;

	SetStunned(*player, eStateChangeType::PUSH);
	GameMessages::PlayFXEffect(player->GetObjectID(), TeleportEffect, u"teleportBeam", "teleportBeam").Send(UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::PlayFXEffect(player->GetObjectID(), TeleportEffect, u"teleportRings", "teleportRings").Send(UNASSIGNED_SYSTEM_ADDRESS);
	auto delay = RenderComponent::PlayAnimation(player, u"lup-teleport");
	if (delay <= 0.0f) delay = DefaultTransferDelay;

	const auto playerID = player->GetObjectID();
	self->AddCallbackTimer(delay, [self, playerID]() {
		Transfer(self, Game::entityManager->GetEntity(playerID));
	});
}

void DLUVanityZoneTransfer::Transfer(Entity* self, Entity* player) {
	if (!self || !player) return;
	auto* const characterComponent = player->GetComponent<CharacterComponent>();
	if (!characterComponent) return;

	GameMessages::StopFXEffect(player->GetObjectID(), true, "teleportBeam").Send(UNASSIGNED_SYSTEM_ADDRESS);
	GameMessages::StopFXEffect(player->GetObjectID(), true, "teleportRings").Send(UNASSIGNED_SYSTEM_ADDRESS);
	SetStunned(*player, eStateChangeType::POP);

	auto* const character = player->GetCharacter();
	if (character && self->HasVar(u"spawnPoint")) character->SetTargetScene(self->GetVarAsString(u"spawnPoint"));
	characterComponent->SendToZone(GetTransferZone(*self));
}

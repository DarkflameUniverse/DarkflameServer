#include "MountBehavior.h"

#include "BehaviorContext.h"
#include "Entity.h"
#include "EntityManager.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"

void MountBehavior::Handle(BehaviorContext* context, RakNet::BitStream& bitStream, const BehaviorBranchContext branch) {
	if (m_Mount) return;
	auto* const caster = Game::entityManager->GetEntity(context->caster);
	if (!caster) return;

	// The possessed object casting it: its possessor gets off it
	Entity* rider = nullptr;
	Entity* mount = nullptr;
	if (const auto* const possessable = caster->GetComponent<PossessableComponent>(); possessable && possessable->GetPossessor() != LWOOBJID_EMPTY) {
		rider = Game::entityManager->GetEntity(possessable->GetPossessor());
		mount = caster;
	} else if (const auto* const possessor = caster->GetComponent<PossessorComponent>(); possessor && possessor->GetPossessable() != LWOOBJID_EMPTY) {
		rider = caster;
		mount = Game::entityManager->GetEntity(possessor->GetPossessable());
	}
	auto* const possessor = rider ? rider->GetComponent<PossessorComponent>() : nullptr;
	if (possessor && mount && possessor->GetPossessable() == mount->GetObjectID()) possessor->Dismount(mount);
}

void MountBehavior::Calculate(BehaviorContext* context, RakNet::BitStream& bitStream, const BehaviorBranchContext branch) {
	Handle(context, bitStream, branch);
}

void MountBehavior::Load() {
	m_Mount = GetInt("mount", 0) != 0;
}

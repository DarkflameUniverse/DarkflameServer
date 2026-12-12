#include "PossessorComponent.h"
#include "PossessableComponent.h"
#include "CharacterComponent.h"
#include "HavokVehiclePhysicsComponent.h"
#include "EntityManager.h"
#include "GameMessages.h"
#include "RacingMessages.h"
#include "eUnequippableActiveType.h"
#include "InventoryMessages.h"
#include "MovementMessages.h"
#include "ControllablePhysicsComponent.h"
#include "SkillComponent.h"
#include "CombatMessages.h"
#include "ZoneMessages.h"
#include "MountControlComponent.h"

PossessorComponent::PossessorComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	m_Possessable = LWOOBJID_EMPTY;
	RegisterMsg(&PossessorComponent::MsgDismountComplete);
	RegisterMsg(&PossessorComponent::MsgAcknowledgePossession);
	RegisterMsg(&PossessorComponent::MsgDie);
	RegisterMsg(&PossessorComponent::MsgReadyForUpdates);
}

PossessorComponent::~PossessorComponent() {
	if (m_Possessable != LWOOBJID_EMPTY) {
		auto* mount = Game::entityManager->GetEntity(m_Possessable);
		if (mount) {
			auto* possessable = mount->GetComponent<PossessableComponent>();
			if (possessable) {
				if (possessable->GetIsItemSpawned()) {
					const auto* const mountControl = m_Parent->GetComponent<MountControlComponent>();
					GameMessages::MarkInventoryItemAsActive markActive;
					markActive.target = m_Parent->GetObjectID();
					markActive.bActive = false;
					markActive.iType = eUnequippableActiveType::MOUNT;
					markActive.itemID = mountControl ? mountControl->GetMountInventoryID() : LWOOBJID_EMPTY;
					markActive.Send(m_Parent->GetSystemAddress());
				}
				possessable->Dismount();
			}
		}
	}
}

void PossessorComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	outBitStream.Write(m_DirtyPossesor || bIsInitialUpdate);
	if (m_DirtyPossesor || bIsInitialUpdate) {
		if (!bIsInitialUpdate) m_DirtyPossesor = false;
		outBitStream.Write(m_Possessable != LWOOBJID_EMPTY);
		if (m_Possessable != LWOOBJID_EMPTY) {
			outBitStream.Write(m_Possessable);
		}
		outBitStream.Write(m_PossessableType);
	}
}

void PossessorComponent::Mount(Entity* mount) {
	// Don't do anything if we are busy dismounting
	if (GetIsDismounting() || !mount) return;

	auto* possessableComponent = mount->GetComponent<PossessableComponent>();
	if (possessableComponent) {
		possessableComponent->SetPossessor(m_Parent->GetObjectID());
		SetPossessable(mount->GetObjectID());
		SetPossessableType(possessableComponent->GetPossessionType());
		auto* const skills = m_Parent->GetComponent<SkillComponent>();
		if (skills && possessableComponent->GetSkillSet() != 0) skills->UseSkillSet(possessableComponent->GetSkillSet(), mount->GetObjectID());
	}

	// GM's to send
	GameMessages::SetJetPackMode jetPackMode;
	jetPackMode.target = m_Parent->GetObjectID();
	jetPackMode.bUse = false;
	jetPackMode.Send(UNASSIGNED_SYSTEM_ADDRESS);
	if (auto* const physics = m_Parent->GetComponent<ControllablePhysicsComponent>()) physics->SetJetPackMode(jetPackMode.bUse, jetPackMode.effectID, jetPackMode.bBypassChecks);
	if (mount->GetComponent<HavokVehiclePhysicsComponent>()) {
		auto characterComponent = m_Parent->GetComponent<CharacterComponent>();
		if (characterComponent) characterComponent->SetIsRacing(true);
		GameMessages::VehicleUnlockInput unlockInput;
		unlockInput.target = mount->GetObjectID();
		unlockInput.bLockWheels = false;
		unlockInput.Send(m_Parent->GetSystemAddress());
	}

	Game::entityManager->SerializeEntity(m_Parent);
	Game::entityManager->SerializeEntity(mount);
}

void PossessorComponent::Dismount(Entity* mount, bool forceDismount) {
	// Don't do anything if we are busy dismounting
	if (GetIsDismounting() || !mount) return;
	SetIsDismounting(true);

	if (mount) {
		auto* possessableComponent = mount->GetComponent<PossessableComponent>();
		if (possessableComponent) {
			// (the set before the possessor goes: a launcher's ends with its use)
			const auto skillSet = possessableComponent->GetSkillSet();
			auto* const skills = m_Parent->GetComponent<SkillComponent>();
			if (skills && skillSet != 0) skills->RemoveSkillSet(skillSet, mount->GetObjectID());
			possessableComponent->SetPossessor(LWOOBJID_EMPTY);
			if (forceDismount) possessableComponent->ForceDepossess();
		}
		Game::entityManager->SerializeEntity(m_Parent);
		Game::entityManager->SerializeEntity(mount);

		if (mount->GetComponent<HavokVehiclePhysicsComponent>()) {
			auto characterComponent = m_Parent->GetComponent<CharacterComponent>();
			if (characterComponent) characterComponent->SetIsRacing(false);
		}
	}
}

void PossessorComponent::OnDismountComplete(const LWOOBJID mountId) {
	auto* mount = Game::entityManager->GetEntity(mountId);
	// make sure we have the things we need and they aren't null
	if (!mount) return;
	if (!GetIsDismounting()) return;
	SetIsDismounting(false);
	SetPossessable(LWOOBJID_EMPTY);
	SetPossessableType(ePossessionType::NO_POSSESSION);

	// The mount item is no longer ridden: its active mark goes
	auto* const mountControl = m_Parent->GetComponent<MountControlComponent>();
	if (mountControl) {
		if (mountControl->GetMountInventoryID() != LWOOBJID_EMPTY) {
			GameMessages::MarkInventoryItemAsActive markActive;
			markActive.target = m_Parent->GetObjectID();
			markActive.bActive = false;
			markActive.iType = eUnequippableActiveType::MOUNT;
			markActive.itemID = mountControl->GetMountInventoryID();
			markActive.Send(m_Parent->GetSystemAddress());
		}
		mountControl->SetMountInventoryID(LWOOBJID_EMPTY);
	}

	// Set that the controllabel phsyics comp is teleporting
	auto* controllablePhysicsComponent = m_Parent->GetComponent<ControllablePhysicsComponent>();
	if (controllablePhysicsComponent) controllablePhysicsComponent->SetIsTeleporting(true);

	// Call dismoint on the possessable comp to let it handle killing the possessable
	auto* possessableComponent = mount->GetComponent<PossessableComponent>();
	if (possessableComponent) possessableComponent->Dismount();

	// Update the entity that was possessing
	Game::entityManager->SerializeEntity(m_Parent);
}

bool PossessorComponent::MsgDismountComplete(GameMessages::NetGameMsgEvent<GameMessages::DismountComplete>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	// If we aren't possessing something, don't do anything
	if (event.msg.mountID == LWOOBJID_EMPTY) return true;
	OnDismountComplete(event.msg.mountID);
	return true;
}

bool PossessorComponent::MsgAcknowledgePossession(GameMessages::NetGameMsgEvent<GameMessages::AcknowledgePossession>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	Game::entityManager->SerializeEntity(m_Parent);
	if (event.msg.possessedObjID != LWOOBJID_EMPTY) {
		auto* mount = Game::entityManager->GetEntity(event.msg.possessedObjID);
		if (mount) Game::entityManager->SerializeEntity(mount);
		// Only now does the client know whose the possessed object is, so the skill set's skills can go on its bar
		auto* const skills = m_Parent->GetComponent<SkillComponent>();
		if (skills && event.msg.possessedObjID == m_Possessable) skills->OnPossessionAcknowledged(event.msg.possessedObjID);
	}
	return true;
}

bool PossessorComponent::MsgDie(GameMessages::NetGameMsgEvent<GameMessages::Die>& event) {
	if (m_Possessable == LWOOBJID_EMPTY) return false;
	auto* const mount = Game::entityManager->GetEntity(m_Possessable);
	if (mount) Dismount(mount, true);
	return false;
}

void PossessorComponent::PossessWhenReady(const LWOOBJID possessable, const ePossessionType type) {
	m_PendingPossessable = possessable;
	m_PendingPossessionType = type;
}

bool PossessorComponent::MsgReadyForUpdates(GameMessages::NetGameMsgEvent<GameMessages::ReadyForUpdates>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	if (m_PendingPossessable == LWOOBJID_EMPTY || event.msg.objectID != m_PendingPossessable) return true;
	auto* const mount = Game::entityManager->GetEntity(m_PendingPossessable);
	m_PendingPossessable = LWOOBJID_EMPTY;
	auto* const possessable = mount ? mount->GetComponent<PossessableComponent>() : nullptr;
	if (!possessable) return true;

	// The possessable's update first, then the player's (live order)
	possessable->SetPossessor(m_Parent->GetObjectID());
	SetPossessable(mount->GetObjectID());
	SetPossessableType(m_PendingPossessionType);
	Game::entityManager->SerializeEntity(mount);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

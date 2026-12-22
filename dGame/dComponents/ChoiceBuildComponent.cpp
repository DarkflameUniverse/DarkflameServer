#include "ChoiceBuildComponent.h"

#include "BitStream.h"
#include "CDChoiceBuildComponentTable.h"
#include "CDClientManager.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "EntityInfo.h"
#include "EntityManager.h"
#include "Game.h"
#include "GameMessages.h"
#include "Logger.h"
#include "QuickBuildComponent.h"

ChoiceBuildComponent::ChoiceBuildComponent(Entity* const parent, const int32_t componentID) : Component{ parent, componentID } {
	const auto* const row = CDClientManager::GetTable<CDChoiceBuildComponentTable>()->GetByID(static_cast<uint32_t>(componentID));
	if (row) {
		m_Selections = row->selections;
		m_ImaginationOverride = row->imaginationOverride;
	}

	// The level's override wins over the row's
	if (m_Parent->HasVar(u"imaginationoverride")) m_ImaginationOverride = m_Parent->GetVarAs<int32_t>(u"imaginationoverride");

	RegisterMsg(&ChoiceBuildComponent::OnChildRemoved);
}

void ChoiceBuildComponent::Serialize(RakNet::BitStream& outBitStream, bool isConstruction) {
	outBitStream.Write(isConstruction || m_Dirty);
	if (isConstruction || m_Dirty) {
		// A construction has no preview to clear
		const auto clearingPreviews = !isConstruction && m_ClearingPreviews;
		outBitStream.Write(clearingPreviews ? eState::BUILDING : m_State);
		outBitStream.Write(m_ChildObject);
		outBitStream.Write(m_UserID);
		if (!isConstruction) {
			// After clearing the previews, the real state is still to be sent
			m_Dirty = clearingPreviews;
			m_SendRealState = clearingPreviews;
			m_ClearingPreviews = false;
		}
	}
}

void ChoiceBuildComponent::Update(float deltaTime) {
	// Updates go out after every entity's Update, so this is the frame after the previews were cleared
	if (!m_SendRealState) return;

	m_SendRealState = false;
	Game::entityManager->SerializeEntity(m_Parent);
}

void ChoiceBuildComponent::OnUse(Entity* originator) {
	// Only a player chooses. A player target is checked against its sender before the message gets here.
	if (!originator || !originator->IsPlayer()) return;

	// One pick at a time
	if (m_State != eState::WAITING) return;

	// One player choosing at a time, unless the one choosing has left the world or walked out of range
	const auto originatorID = originator->GetObjectID();
	const auto* const previousUser = m_UserID != originatorID ? Game::entityManager->GetEntity(m_UserID) : nullptr;
	if (previousUser && IsInRange(*previousUser)) return;

	if (!IsInRange(*originator)) {
		LOG("Player %llu tried to use choice build %llu from out of range", originatorID, m_Parent->GetObjectID());
		return;
	}

	// The client checks this before it sends the use
	if (!CanAfford(*originator)) {
		LOG_DEBUG("Player %llu used choice build %llu without %i imagination", originatorID, m_Parent->GetObjectID(), m_ImaginationOverride);
		return;
	}

	SetState(eState::WAITING, LWOOBJID_EMPTY, originatorID);
	if (previousUser) ClearPreviews();
	Game::entityManager->SerializeEntity(m_Parent);

	// The player who walked off loses the window
	if (previousUser) {
		GameMessages::EnableActivity disable{};
		disable.target = m_Parent->GetObjectID();
		disable.bEnable = false;
		disable.Send(previousUser->GetSystemAddress());
	}

	GameMessages::EnableActivity enable{};
	enable.target = m_Parent->GetObjectID();
	enable.bEnable = true;
	enable.Send(originator->GetSystemAddress());
}

void ChoiceBuildComponent::OnSelectionConfirmed(Entity& sender, const uint32_t index) {
	const auto senderID = sender.GetObjectID();
	if (senderID != m_UserID || m_State != eState::WAITING) {
		LOG("Player %llu confirmed a pick on choice build %llu they are not choosing on", senderID, m_Parent->GetObjectID());
		return;
	}

	if (index >= m_Selections.size()) {
		LOG("Player %llu picked selection %u of choice build %llu, which has %zu", senderID, index, m_Parent->GetObjectID(), m_Selections.size());
		return;
	}

	// The user may have walked off or spent their imagination since the window opened. Let them go, or the choice
	// build stays theirs with no pick coming.
	if (!IsInRange(sender) || !CanAfford(sender)) {
		SetState(eState::WAITING, LWOOBJID_EMPTY, LWOOBJID_EMPTY);
		Game::entityManager->SerializeEntity(m_Parent);
		return;
	}

	EntityInfo info{};
	info.lot = m_Selections[index];
	info.pos = m_Parent->GetPosition();
	info.rot = m_Parent->GetRotation();
	info.spawnerID = m_Parent->GetObjectID();
	info.settings.Insert<bool>(u"is_ChoiceBuild", true);

	auto* const pick = Game::entityManager->CreateEntity(info, nullptr, m_Parent);
	if (!pick) return;

	auto* const quickBuild = pick->GetComponent<QuickBuildComponent>();
	if (quickBuild) {
		// Looked up again when built, since the choice build may be gone by then
		const auto choiceBuildID = m_Parent->GetObjectID();
		quickBuild->AddQuickBuildCompleteCallback([choiceBuildID, index](Entity* builder) {
			auto* const choiceBuildEntity = Game::entityManager->GetEntity(choiceBuildID);
			const auto* const choiceBuild = choiceBuildEntity ? choiceBuildEntity->GetComponent<ChoiceBuildComponent>() : nullptr;
			if (choiceBuild) choiceBuild->OnPickBuilt(index, builder ? builder->GetObjectID() : LWOOBJID_EMPTY);
		});
	}

	SetState(eState::BUILDING, pick->GetObjectID(), senderID);
	Game::entityManager->ConstructEntity(pick);
	Game::entityManager->SerializeEntity(m_Parent);

	// A pick with no quickbuild, such as 16205's smashables, is placed already built
	if (quickBuild) quickBuild->StartQuickBuild(&sender);
	else OnPickBuilt(index, senderID);
}

void ChoiceBuildComponent::OnActivityExit(const Entity& sender) {
	if (sender.GetObjectID() != m_UserID || m_State != eState::WAITING) return;

	SetState(eState::WAITING, LWOOBJID_EMPTY, LWOOBJID_EMPTY);
	ClearPreviews();
	Game::entityManager->SerializeEntity(m_Parent);
}

void ChoiceBuildComponent::SetState(const eState state, const LWOOBJID childObject, const LWOOBJID userID) {
	m_State = state;
	m_ChildObject = childObject;
	m_UserID = userID;
	m_Dirty = true;
}

void ChoiceBuildComponent::ClearPreviews() {
	m_ClearingPreviews = true;
	m_Dirty = true;
}

bool ChoiceBuildComponent::OnChildRemoved(GameMessages::ChildRemoved& msg) {
	if (m_ChildObject == LWOOBJID_EMPTY || msg.childID != m_ChildObject) return false;

	SetState(eState::WAITING, LWOOBJID_EMPTY, LWOOBJID_EMPTY);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

void ChoiceBuildComponent::OnPickBuilt(const uint32_t index, const LWOOBJID builder) const {
	GameMessages::ChoicebuildComplete complete{};
	complete.target = m_Parent->GetObjectID();
	complete.index = index;
	complete.user = builder;
	m_Parent->HandleMsg(complete);
}

bool ChoiceBuildComponent::IsInRange(const Entity& player) const {
	return NiPoint3::DistanceSquared(player.GetPosition(), m_Parent->GetPosition()) <= INTERACTION_DISTANCE * INTERACTION_DISTANCE;
}

bool ChoiceBuildComponent::CanAfford(const Entity& player) const {
	if (m_ImaginationOverride == -1) return true;

	const auto* const destroyable = player.GetComponent<DestroyableComponent>();
	return destroyable && destroyable->GetImagination() >= m_ImaginationOverride;
}

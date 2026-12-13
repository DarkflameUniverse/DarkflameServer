#include "PossessableComponent.h"
#include "ObjectMessages.h"
#include "ScriptMessages.h"
#include "PossessorComponent.h"
#include "EntityManager.h"
#include "Inventory.h"
#include "Item.h"
#include "MovementMessages.h"
#include "PlayerMessages.h"
#include "RollerComponent.h"
#include "SkillComponent.h"

PossessableComponent::PossessableComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&PossessableComponent::OnRequestUse);
	RegisterMsg(&PossessableComponent::MsgGetPossessor);
	RegisterMsg(&PossessableComponent::MsgModifyPlayerZoneStatistic);
	RegisterMsg(&PossessableComponent::MsgSetGhostReferencePosition);
	RegisterMsg(&PossessableComponent::MsgToggleGhostReferenceOverride);
	m_Possessor = LWOOBJID_EMPTY;
}

// The item's animation flag and the PossessableComponent row
void PossessableComponent::LoadDataFromTemplate() {
	CDItemComponent item = Inventory::FindItemComponent(m_Parent->GetLOT());
	m_AnimationFlag = static_cast<eAnimationFlags>(item.animationFlag);

	// Get the possession Type from the CDClient
	auto query = CDClientDatabase::CreatePreppedStmt("SELECT possessionType, depossessOnHit, skillSet FROM PossessableComponent WHERE id = ?;");

	query.bind(1, static_cast<int>(m_ComponentID));

	auto result = query.execQuery();

	// Should a result not exist for this default to attached visible
	if (!result.eof()) {
		m_PossessionType = static_cast<ePossessionType>(result.getIntField("possessionType", 1)); // Default to Attached Visible
		m_DepossessOnHit = static_cast<bool>(result.getIntField("depossessOnHit", 0));
		m_SkillSet = result.getIntField("skillSet", 0);
	} else {
		m_PossessionType = ePossessionType::ATTACHED_VISIBLE;
		m_DepossessOnHit = false;
	}
	result.finalize();
}

void PossessableComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	outBitStream.Write(m_DirtyPossessable || bIsInitialUpdate);
	if (m_DirtyPossessable || bIsInitialUpdate) {
		if (!bIsInitialUpdate) m_DirtyPossessable = false; // reset flag
		outBitStream.Write(m_Possessor != LWOOBJID_EMPTY);
		if (m_Possessor != LWOOBJID_EMPTY) outBitStream.Write(m_Possessor);

		outBitStream.Write(m_AnimationFlag != eAnimationFlags::IDLE_NONE);
		if (m_AnimationFlag != eAnimationFlags::IDLE_NONE) outBitStream.Write(m_AnimationFlag);

		outBitStream.Write(m_ImmediatelyDepossess);
		if (!bIsInitialUpdate) m_ImmediatelyDepossess = false; // reset flag
	}
}

void PossessableComponent::Dismount() {
	SetPossessor(LWOOBJID_EMPTY);
	if (m_ItemSpawned) m_Parent->ScheduleKillAfterUpdate();
}

void PossessableComponent::SetPossessor(const LWOOBJID value) {
	const auto previous = m_Possessor;
	m_Possessor = value;
	m_DirtyPossessable = true;
	if (previous == LWOOBJID_EMPTY || value != LWOOBJID_EMPTY) return;
	if (auto* const skills = m_Parent->GetComponent<SkillComponent>()) skills->ForgetSkillSetSkills();
	if (auto* const roller = m_Parent->GetComponent<RollerComponent>()) roller->OnPossessorLeft();
}

int32_t PossessableComponent::GetSkillSet() const {
	const auto* const roller = m_Parent->GetComponent<RollerComponent>();
	if (roller && roller->GetSkillSetID() != 0) return roller->GetSkillSetID();
	return m_SkillSet;
}

bool PossessableComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	// A launcher seats its own user
	if (event.msg.IsMissionChoice() || m_Parent->GetComponent<RollerComponent>()) return false;
	auto* const originator = event.user;
	auto* possessor = originator->GetComponent<PossessorComponent>();
	if (possessor) {
		possessor->Mount(m_Parent);
	}
	return true;
}

template<typename Msg>
bool PossessableComponent::ForwardToDriver(GameMessages::NetGameMsgEvent<Msg>& event) const {
	if (!event.IsFromClient() || !event.sender || m_Possessor == LWOOBJID_EMPTY) return false;
	if (event.sender->GetObjectID() != m_Possessor || event.sender == m_Parent) return false;
	return event.sender->HandleMsg(event);
}

bool PossessableComponent::MsgModifyPlayerZoneStatistic(GameMessages::NetGameMsgEvent<GameMessages::ModifyPlayerZoneStatistic>& event) {
	return ForwardToDriver(event);
}

bool PossessableComponent::MsgSetGhostReferencePosition(GameMessages::NetGameMsgEvent<GameMessages::SetGhostReferencePosition>& event) {
	return ForwardToDriver(event);
}

bool PossessableComponent::MsgToggleGhostReferenceOverride(GameMessages::NetGameMsgEvent<GameMessages::ToggleGhostReferenceOverride>& event) {
	return ForwardToDriver(event);
}

bool PossessableComponent::MsgGetPossessor(GameMessages::GetPossessor& msg) {
	msg.possessorID = m_Possessor;
	msg.possessionType = static_cast<int32_t>(m_PossessionType);
	return true;
}

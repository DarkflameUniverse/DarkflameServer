#include "ChoiceBuildComponent.h"

#include "ActivityMessages.h"
#include "CDChoiceBuildComponentTable.h"
#include "CDClientManager.h"
#include "DestroyableComponent.h"
#include "Entity.h"
#include "EntityInfo.h"
#include "EntityManager.h"
#include "Game.h"
#include "GameMessages.h"
#include "QuickBuildComponent.h"
#include "ScriptMessages.h"

ChoiceBuildComponent::ChoiceBuildComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&ChoiceBuildComponent::OnRequestUse);
	RegisterMsg(&ChoiceBuildComponent::MsgChoiceBuildSelectionConfirmed);
	RegisterMsg(&ChoiceBuildComponent::MsgRequestActivityExit);
	RegisterMsg(&ChoiceBuildComponent::MsgChildRemoved);
}

void ChoiceBuildComponent::LoadDataFromTemplate() {
	const auto* const row = CDClientManager::GetTable<CDChoiceBuildComponentTable>()->GetByID(m_ComponentID);
	if (!row) return;
	m_Selections = row->selections;
	m_ImaginationOverride = row->imaginationOverride.value_or(-1);
}

void ChoiceBuildComponent::LoadConfigData() {
	if (m_Parent->HasVar(u"imaginationoverride")) m_ImaginationOverride = m_Parent->GetVar<int32_t>(u"imaginationoverride");
}

void ChoiceBuildComponent::Serialize(RakNet::BitStream& outBitStream, const bool isConstruction) {
	outBitStream.Write(isConstruction || m_Dirty);
	if (isConstruction || m_Dirty) {
		outBitStream.Write(m_State);
		outBitStream.Write(m_ChildObject);
		outBitStream.Write(m_UserID);
	}
	if (!isConstruction) m_Dirty = false;
}

bool ChoiceBuildComponent::CanAfford(const Entity& player) const {
	if (m_ImaginationOverride == -1) return true;
	const auto* const destroyable = player.GetComponent<DestroyableComponent>();
	return destroyable && destroyable->GetImagination() >= m_ImaginationOverride;
}

bool ChoiceBuildComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	if (event.msg.IsMissionChoice() || !event.user) return false;
	auto& user = *event.user;

	// One pick at a time, and one player choosing at a time (a user who left the world no longer holds it)
	if (m_State != eState::Waiting) return true;
	if (m_UserID != LWOOBJID_EMPTY && m_UserID != user.GetObjectID() && Game::entityManager->GetEntity(m_UserID)) return true;

	// The client refuses the use itself without the imagination; one that sends it anyway is refused here
	if (!CanAfford(user)) return true;

	// The user goes out before the window opens: the client puts it in its confirm
	SetState(eState::Waiting, LWOOBJID_EMPTY, user.GetObjectID());
	Game::entityManager->SerializeEntity(m_Parent);

	GameMessages::EnableActivity enable;
	enable.target = m_Parent->GetObjectID();
	enable.bEnable = true;
	enable.Send(user.GetSystemAddress());
	return true;
}

bool ChoiceBuildComponent::MsgChoiceBuildSelectionConfirmed(GameMessages::NetGameMsgEvent<GameMessages::ChoiceBuildSelectionConfirmed>& event) {
	// The user's own client confirms (it names the user it was sent, or 0 when the user had not reached it yet)
	auto* const user = event.IsFromClient() ? event.sender : Game::entityManager->GetEntity(event.msg.user);
	if (!user || user->GetObjectID() != m_UserID || m_State != eState::Waiting) return false;
	if (event.msg.user != LWOOBJID_EMPTY && event.msg.user != m_UserID) return false;
	if (event.msg.index >= m_Selections.size()) return false;
	const auto index = event.msg.index;

	// The pick stands where the choice build stands, as its child
	EntityInfo info{};
	info.lot = m_Selections[index];
	info.pos = m_Parent->GetPosition();
	info.rot = m_Parent->GetRotation();
	info.spawnerID = m_Parent->GetObjectID();
	info.settings.Insert<bool>(u"is_ChoiceBuild", true);
	auto* const pick = Game::entityManager->CreateEntity(info, nullptr, m_Parent);
	if (!pick) return false;

	SetState(eState::Building, pick->GetObjectID(), m_UserID);

	auto* const quickBuild = pick->GetComponent<QuickBuildComponent>();
	if (quickBuild) {
		// Looked up again when built: the choice build may be gone by then
		const auto choiceBuildID = m_Parent->GetObjectID();
		quickBuild->AddQuickBuildCompleteCallback([choiceBuildID, index](Entity* builder) {
			auto* const choiceBuild = Game::entityManager->GetEntity(choiceBuildID);
			auto* const component = choiceBuild ? choiceBuild->GetComponent<ChoiceBuildComponent>() : nullptr;
			if (component) component->OnPickBuilt(index, builder ? builder->GetObjectID() : LWOOBJID_EMPTY);
		});
	}

	Game::entityManager->ConstructEntity(pick);
	Game::entityManager->SerializeEntity(m_Parent);

	// The user starts building it at once (the RebuildStart every client sends for it once it shows comes after)
	if (quickBuild) quickBuild->StartQuickBuild(user);
	return true;
}

bool ChoiceBuildComponent::MsgRequestActivityExit(GameMessages::NetGameMsgEvent<GameMessages::RequestActivityExit>& event) {
	// The user closed the window without a pick (the client sends no user in it: the sender is the one that counts)
	auto* const user = event.IsFromClient() ? event.sender : Game::entityManager->GetEntity(event.msg.userID);
	if (!user || user->GetObjectID() != m_UserID || m_State != eState::Waiting) return false;
	SetState(eState::Waiting, LWOOBJID_EMPTY, LWOOBJID_EMPTY);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool ChoiceBuildComponent::MsgChildRemoved(GameMessages::ChildRemoved& msg) {
	if (m_ChildObject == LWOOBJID_EMPTY || msg.childID != m_ChildObject) return false;
	BackToWaiting();
	return false;
}

void ChoiceBuildComponent::OnPickBuilt(const uint32_t index, const LWOOBJID builder) {
	GameMessages::ChoicebuildComplete complete;
	complete.target = m_Parent->GetObjectID();
	complete.index = index;
	complete.user = builder;
	m_Parent->HandleMsg(complete);
}

void ChoiceBuildComponent::BackToWaiting() {
	SetState(eState::Waiting, LWOOBJID_EMPTY, LWOOBJID_EMPTY);
	Game::entityManager->SerializeEntity(m_Parent);
}

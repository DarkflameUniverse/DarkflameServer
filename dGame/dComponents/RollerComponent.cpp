#include "RollerComponent.h"

#include "CDClientManager.h"
#include "CDSkillSetsTable.h"
#include "Entity.h"
#include "EntityManager.h"
#include "GeneralUtils.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"
#include "Preconditions.h"
#include "ScriptComponent.h"
#include "SkillComponent.h"

namespace {
	// A level point: the three numbers with character 31 between them
	NiPoint3 LevelPoint(const Entity& entity, const std::u16string& key) {
		const auto parts = GeneralUtils::SplitString(entity.GetVarAsString(key), '\x1f');
		return GeneralUtils::TryParse<NiPoint3>(parts).value_or(NiPoint3Constant::ZERO);
	}
}

RollerComponent::RollerComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&RollerComponent::OnRequestUse);
	RegisterMsg(&RollerComponent::MsgRequestActivityExit);
	RegisterMsg(&RollerComponent::MsgShootingGalleryFire);
	RegisterMsg(&RollerComponent::MsgUpdateProjectileLauncherRotation);
	RegisterMsg(&RollerComponent::MsgSetProjectileLauncherParams);
}

void RollerComponent::LoadConfigData() {
	m_CameraPosition = LevelPoint(*m_Parent, u"activity_camera_pos");
	m_CameraLookAt = LevelPoint(*m_Parent, u"activity_camera_lookat_pos");
}

void RollerComponent::Serialize(RakNet::BitStream& outBitStream, const bool isConstruction) {
	if (isConstruction) {
		outBitStream.Write(m_CameraPosition.x);
		outBitStream.Write(m_CameraPosition.y);
		outBitStream.Write(m_CameraPosition.z);
		outBitStream.Write(m_CameraLookAt.x);
		outBitStream.Write(m_CameraLookAt.y);
		outBitStream.Write(m_CameraLookAt.z);
		outBitStream.Write(m_ProjectileSkill);
	}
	const bool writeUse = isConstruction ? m_UserID != LWOOBJID_EMPTY : m_DirtyUse;
	outBitStream.Write(writeUse);
	if (!writeUse) return;
	if (!isConstruction) m_DirtyUse = false;
	outBitStream.Write<double>(m_ProjectileVelocity);
	outBitStream.Write<double>(m_Cooldown);
	outBitStream.Write<double>(m_MinDistance);
	outBitStream.Write(m_MuzzlePosition.x);
	outBitStream.Write(m_MuzzlePosition.y);
	outBitStream.Write(m_MuzzlePosition.z);
	outBitStream.Write(m_AngleToFire);
	outBitStream.Write(m_Facing.x);
	outBitStream.Write(m_Facing.y);
	outBitStream.Write(m_Facing.z);
	outBitStream.Write(m_UserID);
	outBitStream.Write(m_CameraFOV);
}

bool RollerComponent::StartUse(Entity& user) {
	if (m_UserID != LWOOBJID_EMPTY) return false;
	const auto& precondition = m_Parent->GetCheckPrecondition();
	if (!precondition.empty() && !PreconditionExpression(GeneralUtils::UTF16ToWTF8(precondition)).Check(&user)) return false;
	auto* const possessor = user.GetComponent<PossessorComponent>();
	auto* const possessable = m_Parent->GetComponent<PossessableComponent>();
	if (possessable && (!possessor || possessor->GetPossessable() != LWOOBJID_EMPTY || possessor->GetIsDismounting())) return false;

	m_UserID = user.GetObjectID();
	m_DirtyUse = true;

	// The skill load out's level for this use (the script's answer), its skill set and the set's first skill to fire
	GameMessages::GetActiveSkillLoadLevel loadLevel;
	loadLevel.target = m_Parent->GetObjectID();
	m_Parent->HandleMsg(loadLevel);
	m_SkillSetID = CDClientManager::GetTable<CDProjectileLauncherComponentTable>()->GetSkillSetID(m_ComponentID, loadLevel.iLoadLevel);
	const auto* const set = m_SkillSetID != 0 ? CDClientManager::GetTable<CDSkillSetsTable>()->Get(m_SkillSetID) : nullptr;
	if (set && set->slots[0] > 0) m_ProjectileSkill = static_cast<uint32_t>(set->slots[0]);

	// The user sits in it (the possession gives the skill set), or, without a seat, just gets the set
	if (possessable) {
		possessor->Mount(m_Parent);
	} else if (auto* const skills = user.GetComponent<SkillComponent>(); skills && m_SkillSetID != 0) {
		skills->UseSkillSet(m_SkillSetID, m_Parent->GetObjectID());
	}

	const auto& userAddress = user.GetSystemAddress();
	GameMessages::UseLauncher useLauncher;
	useLauncher.target = m_Parent->GetObjectID();
	useLauncher.userID = m_UserID;
	useLauncher.Send(userAddress);
	GameMessages::SetActiveProjectileSkill activeSkill;
	activeSkill.target = m_Parent->GetObjectID();
	activeSkill.skillID = static_cast<int32_t>(m_ProjectileSkill);
	activeSkill.Send(userAddress);
	GameMessages::StartLauncher startLauncher;
	startLauncher.target = m_Parent->GetObjectID();
	startLauncher.Send(userAddress);

	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

void RollerComponent::EndUse() {
	if (m_UserID == LWOOBJID_EMPTY) return;
	auto* const user = Game::entityManager->GetEntity(m_UserID);
	auto* const possessor = user ? user->GetComponent<PossessorComponent>() : nullptr;
	if (possessor && m_Parent->GetComponent<PossessableComponent>() && possessor->GetPossessable() == m_Parent->GetObjectID()) {
		// Getting off takes the skill set and ends the use (OnPossessorLeft)
		possessor->Dismount(m_Parent, true);
		if (m_UserID == LWOOBJID_EMPTY) return;
	} else if (auto* const skills = user ? user->GetComponent<SkillComponent>() : nullptr; skills && m_SkillSetID != 0) {
		skills->RemoveSkillSet(m_SkillSetID, m_Parent->GetObjectID());
	}
	OnPossessorLeft();
}

void RollerComponent::OnPossessorLeft() {
	if (m_UserID == LWOOBJID_EMPTY) return;
	m_UserID = LWOOBJID_EMPTY;
	m_SkillSetID = 0;
	m_MuzzlePosition = NiPoint3Constant::ZERO;
	m_Facing = NiPoint3Constant::ZERO;
	m_AngleToFire = 0.0f;
	m_DirtyUse = true;

	// Every client's launcher lets its user go and turns back
	GameMessages::ActivityExit exit;
	exit.target = m_Parent->GetObjectID();
	exit.Send(UNASSIGNED_SYSTEM_ADDRESS);
	Game::entityManager->SerializeEntity(m_Parent);
}

bool RollerComponent::FromTheUser(const bool fromClient, const Entity* const sender) const {
	if (!fromClient) return true;
	return m_UserID != LWOOBJID_EMPTY && sender && sender->GetObjectID() == m_UserID;
}

bool RollerComponent::OnRequestUse(GameMessages::RequestUseEvent& event) {
	if (event.msg.IsMissionChoice() || !event.user) return false;
	StartUse(*event.user);
	return true;
}

bool RollerComponent::MsgRequestActivityExit(GameMessages::NetGameMsgEvent<GameMessages::RequestActivityExit>& event) {
	// Only the user leaves, and only themselves
	if (!FromTheUser(event.IsFromClient(), event.sender) || event.msg.userID != m_UserID) return false;
	EndUse();
	return true;
}

bool RollerComponent::MsgShootingGalleryFire(GameMessages::NetGameMsgEvent<GameMessages::ShootingGalleryFire>& event) {
	// Only the user fires it
	if (!FromTheUser(event.IsFromClient(), event.sender)) return false;
	ScriptComponent::Forward(*m_Parent, event);
	return true;
}

bool RollerComponent::MsgUpdateProjectileLauncherRotation(GameMessages::NetGameMsgEvent<GameMessages::UpdateProjectileLauncherRotation>& event) {
	// Only the user aims it
	if (!FromTheUser(event.IsFromClient(), event.sender) || m_UserID == LWOOBJID_EMPTY) return false;
	m_AngleToFire = event.msg.angle;
	m_Facing = event.msg.facing;
	m_MuzzlePosition = event.msg.muzzlePos;
	m_DirtyUse = true;
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool RollerComponent::MsgSetProjectileLauncherParams(GameMessages::SetProjectileLauncherParams& params) {
	m_PlayerPosOffset = params.playerPosOffset;
	m_ProjectileVelocity = params.projectileVelocity;
	m_Cooldown = params.cooldown;
	m_MinDistance = params.minDistance;
	m_CameraFOV = params.cameraFOV;
	m_DirtyUse = m_DirtyUse || m_UserID != LWOOBJID_EMPTY;
	return true;
}

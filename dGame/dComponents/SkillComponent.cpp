/*
 * Darkflame Universe
 * Copyright 2018
 */

#include "SkillComponent.h"
#include "CDSkillSetsTable.h"
#include "ScriptMessages.h"
#include "GeneralUtils.h"
#include "tinyxml2.h"

#include <algorithm>
#include <sstream>
#include <vector>

#include "BehaviorContext.h"
#include "BehaviorBranchContext.h"
#include "Behavior.h"
#include "CDClientDatabase.h"
#include "dServer.h"
#include "EntityManager.h"
#include "Game.h"
#include "BitStreamUtils.h"
#include "BaseCombatAIComponent.h"
#include "ScriptComponent.h"
#include "BuffComponent.h"
#include "DestroyableComponent.h"
#include "SkillMessages.h"
#include "BehaviorSlot.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "InventoryComponent.h"
#include "CDEmoteTable.h"
#include "CDObjectSkillsTable.h"
#include "GameMessageHandler.h"
#include "EffectsMessages.h"
#include "NiPoint3.h"
#include "CDClientManager.h"
#include "CDSkillBehaviorTable.h"
#include "ServiceType.h"
#include "MessageType/Client.h"
#include "Entity.h"
#include "ObjectLoadState.h"

ProjectileSyncEntry::ProjectileSyncEntry() {
}

std::unordered_map<uint32_t, uint32_t> SkillComponent::m_skillBehaviorCache = {};

bool SkillComponent::IsSkillPending(const uint32_t skillUid) const {
	const auto [begin, end] = m_managedBehaviors.equal_range(skillUid);
	return std::any_of(begin, end, [](const auto& pair) { return pair.second && !pair.second->syncEntries.empty(); });
}

bool SkillComponent::CastPlayerSkill(const uint32_t behaviorId, const uint32_t skillUid, RakNet::BitStream& bitStream, const LWOOBJID target, uint32_t skillID, const int32_t castType) {
	// A skill handle still waiting on syncs is taken: the client logs and drops a second start with it
	if (IsSkillPending(skillUid)) {
		LOG("StartSkill with existing skill handle %u for %llu", skillUid, m_Parent->GetObjectID());
		return false;
	}

	auto* context = new BehaviorContext(this->m_Parent->GetObjectID());

	context->caster = m_Parent->GetObjectID();

	context->skillID = skillID;

	this->m_managedBehaviors.insert({ skillUid, context });

	auto* behavior = Behavior::CreateBehavior(behaviorId);

	const auto branch = BehaviorBranchContext(target, 0);

	behavior->Handle(context, bitStream, branch);

	context->ExecuteUpdates();

	// Cast types 1 (equip cast) and 2 start no cooldown (LWOSkillComponent::msgStartSkill)
	if (!context->failed && m_Parent->IsPlayer() && castType != 1 && castType != 2) StartCooldown(skillID);

	return !context->failed;
}

void SkillComponent::StartCooldown(const uint32_t skillID) {
	const auto& skill = CDClientManager::GetTable<CDSkillBehaviorTable>()->GetSkillByID(skillID);
	// The client keys cooldown groups 0 and up (a null group is -1); skills without a cooldown have none running
	const auto group = static_cast<int32_t>(skill.cooldowngroup);
	if (group < 0 || skill.cooldown <= 0.0f) return;
	// One already running keeps its time left (LWOSkillComponent::msgStartSkill inserts, never overwrites)
	m_CooldownGroups.try_emplace(group, skill.cooldown);
}

void SkillComponent::LoadFromSaveData(const tinyxml2::XMLDocument& doc) {
	m_CooldownGroups.clear();
	const auto* const obj = doc.FirstChildElement("obj");
	const auto* const skil = obj ? obj->FirstChildElement("skil") : nullptr;
	const char* const cooldowns = skil ? skil->Attribute("sc") : nullptr;
	if (!cooldowns) return;

	// Alternating group and seconds, split on ';' and ':' as the client does
	const auto tokens = GeneralUtils::SplitString(std::string(cooldowns), ';');
	for (const auto& entry : tokens) {
		const auto pair = GeneralUtils::SplitString(entry, ':');
		if (pair.size() != 2) continue;
		const auto group = GeneralUtils::TryParse<int32_t>(pair[0]);
		const auto left = GeneralUtils::TryParse<float>(pair[1]);
		if (group && left && *left > 0.0f) m_CooldownGroups[*group] = *left;
	}
}

void SkillComponent::WriteSaveData(tinyxml2::XMLDocument& doc) {
	auto* const obj = doc.FirstChildElement("obj");
	if (!obj) return;
	auto* skil = obj->FirstChildElement("skil");
	if (!skil) skil = obj->InsertNewChildElement("skil");

	// Live: <skil/> with nothing running, else e.g. <skil sc="17:15.6958;"/>
	std::ostringstream cooldowns;
	for (const auto& [group, left] : m_CooldownGroups) cooldowns << group << ':' << left << ';';
	if (cooldowns.view().empty()) skil->DeleteAttribute("sc");
	else skil->SetAttribute("sc", cooldowns.str().c_str());
}

void SkillComponent::SyncPlayerSkill(const uint32_t skillUid, const uint32_t syncId, RakNet::BitStream& bitStream) {
	const auto index = this->m_managedBehaviors.equal_range(skillUid);

	if (index.first == this->m_managedBehaviors.end()) {
		LOG("Failed to find skill with uid (%i)!", skillUid, syncId);

		return;
	}

	// A dead caster's sync only ends that behavior: LWOSkillComponent::MsgSyncSkill drops it unrun
	const auto* const destroyable = m_Parent->GetComponent<DestroyableComponent>();
	if (destroyable && destroyable->GetIsDead()) {
		for (auto it = index.first; it != index.second; ++it) {
			auto& entries = it->second->syncEntries;
			const auto entry = std::find_if(entries.begin(), entries.end(), [syncId](const auto& sync) { return sync.handle == syncId; });
			if (entry == entries.end()) continue;
			entries.erase(entry);
			return;
		}
		LOG("Failed to find sync id (%i) for skill with uid (%i)!", syncId, skillUid);
		return;
	}

	bool foundSyncId = false;
	for (auto it = index.first; it != index.second && !foundSyncId; ++it) {
		const auto& context = it->second;

		foundSyncId = context->SyncBehavior(syncId, bitStream);
	}

	if (!foundSyncId) {
		LOG("Failed to find sync id (%i) for skill with uid (%i)!", syncId, skillUid);
	}
}


void SkillComponent::SyncPlayerProjectile(const LWOOBJID projectileId, RakNet::BitStream& bitStream, const LWOOBJID target) {
	auto index = -1;

	for (auto i = 0u; i < this->m_managedProjectiles.size(); ++i) {
		const auto& projectile = this->m_managedProjectiles.at(i);

		if (projectile.id == projectileId) {
			index = i;

			break;
		}
	}

	if (index == -1) {
		LOG("Failed to find projectile id (%llu)!", projectileId);

		return;
	}

	const auto sync_entry = this->m_managedProjectiles.at(index);

	auto query = CDClientDatabase::CreatePreppedStmt(
		"SELECT behaviorID FROM SkillBehavior WHERE skillID = (SELECT skillID FROM ObjectSkills WHERE objectTemplate = ?);");
	query.bind(1, static_cast<int>(sync_entry.lot));

	auto result = query.execQuery();

	if (result.eof()) {
		LOG("Failed to find skill id for (%i)!", sync_entry.lot);

		return;
	}

	const auto behavior_id = static_cast<uint32_t>(result.getIntField("behaviorID"));

	result.finalize();

	auto* behavior = Behavior::CreateBehavior(behavior_id);

	auto branch = sync_entry.branchContext;

	branch.isProjectile = true;

	if (target != LWOOBJID_EMPTY) {
		branch.target = target;
	}

	behavior->Handle(sync_entry.context, bitStream, branch);

	this->m_managedProjectiles.erase(this->m_managedProjectiles.begin() + index);

	GameMessages::ActivityNotify notify;
	// The projectile's LOT: sg_cannon.lua compares it with its super charge cannon ball (6297)
	notify.notification.Insert<int32_t>(u"shot_done", sync_entry.lot);
	m_Parent->OnActivityNotify(notify);
}

void SkillComponent::RegisterPlayerProjectile(const LWOOBJID projectileId, BehaviorContext* context, const BehaviorBranchContext& branch, const LOT lot) {
	ProjectileSyncEntry entry;

	entry.context = context;
	entry.branchContext = branch;
	entry.lot = lot;
	entry.id = projectileId;
	entry.skillId = context->skillID;

	this->m_managedProjectiles.push_back(entry);
}

void SkillComponent::Run(const float deltaTime) {
	for (auto it = m_CooldownGroups.begin(); it != m_CooldownGroups.end();) {
		it->second -= deltaTime;
		it = it->second <= 0.0f ? m_CooldownGroups.erase(it) : std::next(it);
	}

	// Timed temporary skills run out (LWOSkillComponent::Run); counted ones last until used up
	for (auto it = m_TemporarySkills.begin(); it != m_TemporarySkills.end();) {
		if (it->second.timeLeft <= 0.0f) {
			++it;
			continue;
		}
		it->second.timeLeft -= deltaTime;
		it = it->second.timeLeft <= 0.0f ? m_TemporarySkills.erase(it) : std::next(it);
	}

	if (!m_Parent->HasComponent(eReplicaComponentType::BASE_COMBAT_AI) && m_Parent->GetLOT() != 1) {
		CalculateUpdate(deltaTime);
	}

	if (m_Parent->IsPlayer()) {
		for (const auto& pair : this->m_managedBehaviors) pair.second->UpdatePlayerSyncs(deltaTime);
	}

	std::multimap<uint32_t, BehaviorContext*> keep{};

	for (const auto& pair : this->m_managedBehaviors) {
		auto* context = pair.second;

		if (context == nullptr) {
			continue;
		}

		if (context->clientInitalized) {
			context->CalculateUpdate(deltaTime);
		} else {
			context->Update(deltaTime);
		}

		// Cleanup old behaviors
		if (context->syncEntries.empty() && context->timerEntries.empty()) {
			auto any = false;

			for (const auto& projectile : this->m_managedProjectiles) {
				if (projectile.context == context) {
					any = true;

					break;
				}
			}

			if (!any) {
				context->Reset();

				delete context;

				context = nullptr;

				continue;
			}
		}

		keep.insert({ pair.first, context });
	}

	this->m_managedBehaviors = keep;
}

void SkillComponent::Reset() {
	for (const auto& behavior : this->m_managedBehaviors) {
		delete behavior.second;
	}

	this->m_managedProjectiles.clear();
	this->m_managedBehaviors.clear();
}

void SkillComponent::EndSkill(const uint32_t skillUid) {
	const auto [begin, end] = m_managedBehaviors.equal_range(skillUid);
	for (auto it = begin; it != end; ++it) {
		auto* const context = it->second;
		if (!context) continue;
		std::erase_if(m_managedProjectiles, [context](const ProjectileSyncEntry& projectile) { return projectile.context == context; });
		// End what the skill started, but drop its pending timers (Reset would run them now: a late hit)
		for (const auto& entry : context->endEntries) entry.behavior->End(context, entry.branchContext, entry.second);
		context->endEntries.clear();
		context->timerEntries.clear();
		context->syncEntries.clear();
		context->scheduledUpdates.clear();
		delete context;
	}
	m_managedBehaviors.erase(begin, end);
}

void SkillComponent::Interrupt() {
	// TODO: need to check immunities on the destroyable component, but they aren't implemented
	auto* combat = m_Parent->GetComponent<BaseCombatAIComponent>();
	if (combat != nullptr && combat->GetStunImmune()) return;

	for (const auto& behavior : this->m_managedBehaviors) {
		for (const auto& behaviorEndEntry : behavior.second->endEntries) {
			behaviorEndEntry.behavior->End(behavior.second, behaviorEndEntry.branchContext, behaviorEndEntry.second);
		}
		behavior.second->endEntries.clear();
		if (m_Parent->IsPlayer()) continue;
		behavior.second->Interrupt();
	}

}

void SkillComponent::CancelSkillCast() {
	for (const auto& [skillUid, context] : m_managedBehaviors) {
		if (!context) continue;
		// A timer with a duration is one a duration behavior started for its action
		std::vector<BehaviorTimerEntry> ended;
		std::vector<BehaviorTimerEntry> kept;
		for (const auto& entry : context->timerEntries) (entry.branchContext.duration > 0.0f ? ended : kept).push_back(entry);
		context->timerEntries = std::move(kept);
		for (const auto& entry : ended) entry.behavior->Timer(context, entry.branchContext, entry.second);
	}
}

void SkillComponent::RegisterCalculatedProjectile(const LWOOBJID projectileId, BehaviorContext* context, const BehaviorBranchContext& branch, const LOT lot, const float maxTime,
	const NiPoint3& startPosition, const NiPoint3& velocity, const bool trackTarget, const float trackRadius) {
	ProjectileSyncEntry entry;

	entry.context = context;
	entry.branchContext = branch;
	entry.lot = lot;
	entry.calculation = true;
	entry.time = 0;
	entry.maxTime = maxTime;
	entry.id = projectileId;
	entry.startPosition = startPosition;
	entry.lastPosition = startPosition;
	entry.velocity = velocity;
	entry.trackTarget = trackTarget;
	entry.trackRadius = trackRadius;

	this->m_managedProjectiles.push_back(entry);
}

bool SkillComponent::CastSkill(const uint32_t skillId, LWOOBJID target, const LWOOBJID optionalOriginatorID, const int32_t castType) {
	uint32_t behaviorId = -1;
	// try to find it via the cache
	const auto& pair = m_skillBehaviorCache.find(skillId);

	// if it's not in the cache look it up and cache it
	if (pair == m_skillBehaviorCache.end()) {
		// A skill with no SkillBehavior row has no behavior (the table answers an empty row for it)
		const auto& skill = CDClientManager::GetTable<CDSkillBehaviorTable>()->GetSkillByID(skillId);
		behaviorId = skill.skillID == skillId ? skill.behaviorID : -1;
		m_skillBehaviorCache.insert_or_assign(skillId, behaviorId);
	} else {
		behaviorId = pair->second;
	}

	// check to see if we got back a valid behavior
	if (behaviorId == -1) {
		LOG_DEBUG("Tried to cast skill %i but found no behavior", skillId);
		return false;
	}

	return CalculateBehavior(skillId, behaviorId, target, false, false, optionalOriginatorID, castType).success;
}


SkillExecutionResult SkillComponent::CalculateBehavior(
	const uint32_t skillId,
	const uint32_t behaviorId,
	const LWOOBJID target,
	const bool ignoreTarget,
	const bool clientInitalized,
	const LWOOBJID originatorOverride,
	const int32_t castType) {
	RakNet::BitStream bitStream{};

	auto* behavior = Behavior::CreateBehavior(behaviorId);

	auto* context = new BehaviorContext(originatorOverride != LWOOBJID_EMPTY ? originatorOverride : this->m_Parent->GetObjectID(), true);

	context->caster = m_Parent->GetObjectID();

	context->skillID = skillId;

	context->clientInitalized = clientInitalized;

	context->foundTarget = target != LWOOBJID_EMPTY || ignoreTarget || clientInitalized;

	behavior->Calculate(context, bitStream, { target, 0 });

	GameMessages::CastSkill castSkill;
	castSkill.skillID = skillId;
	m_Parent->HandleMsg(castSkill);

	if (!context->foundTarget) {
		delete context;

		// Invalid attack
		return { false, 0 };
	}

	this->m_managedBehaviors.insert({ context->skillUId, context });

	if (!clientInitalized) {
		// Echo start skill
		GameMessages::EchoStartSkill start;
		start.target = this->m_Parent->GetObjectID();

		start.iCastType = castType;
		start.skillID = skillId;
		start.uiSkillHandle = context->skillUId;
		start.optionalOriginatorID = context->originator;
		start.optionalTargetID = target;

		start.originatorRot = GameMessages::EchoStartSkill::LIVE_ORIGINATOR_ROT;
		//start.optionalTargetID = target;

		start.sBitStream.assign(reinterpret_cast<char*>(bitStream.GetData()), bitStream.GetNumberOfBytesUsed());

		start.Send(UNASSIGNED_SYSTEM_ADDRESS);
	}

	context->ExecuteUpdates();

	// Valid attack
	return { true, context->skillTime };
}

void SkillComponent::CalculateUpdate(const float deltaTime) {
	if (this->m_managedBehaviors.empty())
		return;

	for (const auto& managedBehavior : this->m_managedBehaviors) {
		if (managedBehavior.second == nullptr) {
			continue;
		}

		managedBehavior.second->CalculateUpdate(deltaTime);
	}

	for (auto& managedProjectile : this->m_managedProjectiles) {
		auto entry = managedProjectile;

		if (!entry.calculation) continue;

		entry.time += deltaTime;

		auto* origin = Game::entityManager->GetEntity(entry.context->originator);

		if (origin == nullptr) {
			continue;
		}

		auto* const originCombat = origin->GetComponent<BaseCombatAIComponent>();
		const auto targets = originCombat ? originCombat->GetTargetsInPhantom() : std::vector<LWOOBJID>{};

		const auto position = entry.startPosition + (entry.velocity * entry.time);

		for (const auto& targetId : targets) {
			auto* target = Game::entityManager->GetEntity(targetId);

			const auto targetPosition = target->GetPosition();

			const auto closestPoint = Vector3::ClosestPointOnLine(entry.lastPosition, position, targetPosition);

			const auto distance = Vector3::DistanceSquared(targetPosition, closestPoint);

			if (distance > 3 * 3) {
				// TODO There is supposed to be an implementation for homing projectiles here
				continue;
			}

			entry.branchContext.target = targetId;

			SyncProjectileCalculation(entry);

			entry.time = entry.maxTime;

			break;
		}

		entry.lastPosition = position;

		managedProjectile = entry;
	}

	std::vector<ProjectileSyncEntry> valid;

	for (auto& entry : this->m_managedProjectiles) {
		if (entry.calculation) {
			if (entry.time >= entry.maxTime) {
				entry.branchContext.target = LWOOBJID_EMPTY;

				SyncProjectileCalculation(entry);

				continue;
			}
		}

		valid.push_back(entry);
	}

	this->m_managedProjectiles = valid;
}


void SkillComponent::SyncProjectileCalculation(const ProjectileSyncEntry& entry) const {
	auto* other = Game::entityManager->GetEntity(entry.branchContext.target);

	if (other == nullptr) {
		if (entry.branchContext.target != LWOOBJID_EMPTY) {
			LOG("Invalid projectile target (%llu)!", entry.branchContext.target);
		}

		return;
	}

	auto query = CDClientDatabase::CreatePreppedStmt(
		"SELECT behaviorID FROM SkillBehavior WHERE skillID = (SELECT skillID FROM ObjectSkills WHERE objectTemplate = ?);");
	query.bind(1, static_cast<int>(entry.lot));
	auto result = query.execQuery();

	if (result.eof()) {
		LOG("Failed to find skill id for (%i)!", entry.lot);

		return;
	}

	const auto behaviorId = static_cast<uint32_t>(result.getIntField("behaviorID"));

	result.finalize();

	auto* behavior = Behavior::CreateBehavior(behaviorId);

	RakNet::BitStream bitStream{};

	behavior->Calculate(entry.context, bitStream, entry.branchContext);

	GameMessages::DoClientProjectileImpact projectileImpact;
	projectileImpact.target = this->m_Parent->GetObjectID();

	projectileImpact.sBitStream.assign(reinterpret_cast<char*>(bitStream.GetData()), bitStream.GetNumberOfBytesUsed());
	projectileImpact.i64OwnerID = this->m_Parent->GetObjectID();
	projectileImpact.i64OrgID = entry.id;
	projectileImpact.i64TargetID = entry.branchContext.target;

	projectileImpact.Send(UNASSIGNED_SYSTEM_ADDRESS);

	entry.context->ExecuteUpdates();
}

void SkillComponent::HandleUnmanaged(const uint32_t behaviorId, const LWOOBJID target, LWOOBJID source) {
	BehaviorContext context{ source };

	context.unmanaged = true;
	context.caster = target;

	auto* behavior = Behavior::CreateBehavior(behaviorId);

	RakNet::BitStream bitStream{};

	behavior->Handle(&context, bitStream, { target });
}

void SkillComponent::CalculateUnmanaged(const uint32_t behaviorId, const LWOOBJID caster, const LWOOBJID target) {
	BehaviorContext context{ caster, true };

	context.unmanaged = true;
	context.caster = caster;

	auto* behavior = Behavior::CreateBehavior(behaviorId);

	RakNet::BitStream bitStream{};

	behavior->Calculate(&context, bitStream, { target });
}

void SkillComponent::HandleUnCast(const uint32_t behaviorId, const LWOOBJID target) {
	BehaviorContext context{ target };

	context.caster = target;

	auto* behavior = Behavior::CreateBehavior(behaviorId);

	behavior->UnCast(&context, { target });
}

SkillComponent::SkillComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	this->m_skillUid = 0;

	RegisterMsg(&SkillComponent::MsgStartSkill);
	RegisterMsg(&SkillComponent::MsgSyncSkill);
	RegisterMsg(&SkillComponent::MsgRequestServerProjectileImpact);
	RegisterMsg(&SkillComponent::MsgCasterDead);
	RegisterMsg(&SkillComponent::MsgGetSkills);
	RegisterMsg(&SkillComponent::MsgGetSkillInfo);
	RegisterMsg(&SkillComponent::MsgSelectSkill);
	RegisterMsg(&SkillComponent::MsgPlayEmote);
}

SkillComponent::~SkillComponent() {
	Reset();
}

void SkillComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	if (bIsInitialUpdate) outBitStream.Write0();
}

/// <summary>
///		Get a unique skill ID for syncing behaviors to the client
/// </summary>
/// <returns>Unique skill ID</returns>
uint32_t SkillComponent::GetUniqueSkillId() {
	return ++this->m_skillUid;
}

void SkillComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	const auto skillID = state.GetComponentID(eReplicaComponentType::SKILL, -1);
	if (skillID > -1 || entity.GetCharacter()) {
		entity.AddComponent<SkillComponent>(skillID);
	}
}

std::set<uint32_t> SkillComponent::GetClientSkills() const {
	std::set<uint32_t> skills;
	for (const auto& entry : CDClientManager::GetTable<CDObjectSkillsTable>()->Get(m_Parent->GetLOT())) skills.insert(entry.skillID);
	skills.insert(m_SkillSetSkills.begin(), m_SkillSetSkills.end());
	if (auto* const inventory = m_Parent->GetComponent<InventoryComponent>()) {
		for (const auto& [slot, skill] : inventory->GetSkills()) skills.insert(skill);
	}
	return skills;
}

void SkillComponent::AddTemporarySkill(const uint32_t skillID, const int32_t timesCanCast, const float timeSecs, const SystemAddress& sysAddr, const int32_t castType) {
	if (timesCanCast < 1 && timeSecs <= 0.0f) return;

	const auto existing = m_TemporarySkills.find(skillID);
	if (existing != m_TemporarySkills.end()) {
		existing->second.timesCanCast = std::max(existing->second.timesCanCast, timesCanCast);
		existing->second.timeLeft = std::max(existing->second.timeLeft, timeSecs);
	} else {
		// One temporary skill at a time: the client drops the one it had for the new one
		m_TemporarySkills.clear();
		m_TemporarySkills.insert_or_assign(skillID, TemporarySkill{ timesCanCast < 1 ? -1 : timesCanCast, timeSecs > 0.0f ? timeSecs : -1.0f });
	}

	GameMessages::AddSkill addSkill;
	addSkill.target = m_Parent->GetObjectID();
	addSkill.skillID = skillID;
	addSkill.temporary = true;
	addSkill.castType = castType;
	addSkill.slotID = BehaviorSlot::Primary;
	if (timesCanCast >= 1) addSkill.iTimesCanCast = timesCanCast;
	if (timeSecs > 0.0f) addSkill.fTimeSecs = timeSecs;
	addSkill.SendToClient(sysAddr);
}

void SkillComponent::UseTemporarySkill(const uint32_t skillID) {
	const auto it = m_TemporarySkills.find(skillID);
	if (it == m_TemporarySkills.end() || it->second.timesCanCast < 1) return;
	if (--it->second.timesCanCast < 1) m_TemporarySkills.erase(it);
}

int32_t SkillComponent::GetTimesCanCast(const uint32_t skillID) const {
	const auto it = m_TemporarySkills.find(skillID);
	return it == m_TemporarySkills.end() ? -1 : it->second.timesCanCast;
}

void SkillComponent::AllowScriptCast(const uint32_t skillID, std::set<LWOOBJID> targets) {
	if (targets.empty()) return;
	m_ScriptCasts.insert_or_assign(skillID, std::move(targets));
}

bool SkillComponent::IsScriptCastAllowed(const uint32_t skillID, const LWOOBJID target) const {
	const auto it = m_ScriptCasts.find(skillID);
	return it != m_ScriptCasts.end() && it->second.contains(target);
}

bool SkillComponent::IsClientSkill(const uint32_t skillID, const LWOOBJID itemID) const {
	if (GetClientSkills().contains(skillID) || m_TemporarySkills.contains(skillID)) return true;
	if (itemID == LWOOBJID_EMPTY) return false;

	// An item used or consumed: the cast names it (StartSkill's consumableItemID)
	auto* const inventory = m_Parent->GetComponent<InventoryComponent>();
	const auto lot = inventory ? inventory->GetItemOrConsumedLot(itemID) : LOT_NULL;
	if (lot == LOT_NULL) return false;
	for (const auto& entry : CDClientManager::GetTable<CDObjectSkillsTable>()->Get(lot)) {
		if (entry.skillID == skillID && (entry.castOnType == 3 || entry.castOnType == 4)) return true;
	}
	return false;
}

void SkillComponent::UseSkillSet(const int32_t setId, const LWOOBJID possessedId) {
	if (m_SkillSet.setId != 0) RemoveSkillSet(m_SkillSet.setId, m_SkillSet.possessedId);
	m_SkillSet = SkillSetUse{ .setId = setId, .possessedId = possessedId };

	GameMessages::UseSkillSet useSkillSet;
	useSkillSet.target = m_Parent->GetObjectID();
	useSkillSet.possessedId = possessedId;
	useSkillSet.setId = setId;
	useSkillSet.Send(m_Parent->GetSystemAddress());
}

void SkillComponent::RemoveSkillSet(const int32_t setId, const LWOOBJID possessedId) {
	if (m_SkillSet.setId == setId && m_SkillSet.possessedId == possessedId) {
		RevokeSkillSet();
		m_SkillSet = SkillSetUse{};
	}

	GameMessages::UseSkillSet useSkillSet;
	useSkillSet.target = m_Parent->GetObjectID();
	useSkillSet.possessedId = possessedId;
	useSkillSet.setId = setId;
	useSkillSet.bRemove = true;
	useSkillSet.Send(m_Parent->GetSystemAddress());
}

void SkillComponent::OnPossessionAcknowledged(const LWOOBJID possessedId) {
	if (m_SkillSet.setId == 0 || m_SkillSet.possessedId != possessedId || m_SkillSet.skillsGranted) return;
	GrantSkillSet();
}

void SkillComponent::GrantSkillSet() {
	const auto* const set = CDClientManager::GetTable<CDSkillSetsTable>()->Get(m_SkillSet.setId);
	auto* const possessed = Game::entityManager->GetEntity(m_SkillSet.possessedId);
	auto* const skills = possessed ? possessed->GetComponent<SkillComponent>() : nullptr;
	m_SkillSet.skillsGranted = true;
	if (!set || !skills) return;
	for (size_t i = 0; i < set->slots.size(); i++) {
		if (set->slots[i] > 0) skills->GrantSkillSetSkill(set->slots[i], SKILL_SET_SLOTS[i], m_Parent->GetSystemAddress());
	}
}

void SkillComponent::RevokeSkillSet() {
	if (!m_SkillSet.skillsGranted) return;
	m_SkillSet.skillsGranted = false;
	const auto* const set = CDClientManager::GetTable<CDSkillSetsTable>()->Get(m_SkillSet.setId);
	auto* const possessed = Game::entityManager->GetEntity(m_SkillSet.possessedId);
	auto* const skills = possessed ? possessed->GetComponent<SkillComponent>() : nullptr;
	if (!set || !skills) return;
	for (const auto skill : set->slots) {
		if (skill > 0) skills->RevokeSkillSetSkill(skill, m_Parent->GetSystemAddress());
	}
}

void SkillComponent::GrantSkillSetSkill(const uint32_t skillID, const BehaviorSlot slot, const SystemAddress& possessor) {
	m_SkillSetSkills.insert(skillID);
	GameMessages::AddSkill addSkill;
	addSkill.target = m_Parent->GetObjectID();
	addSkill.skillID = skillID;
	addSkill.slotID = slot;
	addSkill.bFromSkillSet = true;
	// A temporary skill would take the place of the set's other skills (the client keeps one temporary skill)
	addSkill.temporary = false;
	addSkill.Send(possessor);
}

void SkillComponent::RevokeSkillSetSkill(const uint32_t skillID, const SystemAddress& possessor) {
	const auto it = m_SkillSetSkills.find(skillID);
	if (it == m_SkillSetSkills.end()) return;
	m_SkillSetSkills.erase(it);
	GameMessages::RemoveSkill removeSkill;
	removeSkill.target = m_Parent->GetObjectID();
	removeSkill.skillID = skillID;
	removeSkill.bFromSkillSet = true;
	removeSkill.Send(possessor);
}

bool SkillComponent::MsgStartSkill(GameMessages::NetGameMsgEvent<GameMessages::StartSkill>& event) {
	if (!event.SenderControlsTarget(m_Parent)) return false;
	auto& cast = event.msg;
	if (cast.skillID == 1561 || cast.skillID == 1562 || cast.skillID == 1541) return true;

	// A client only starts the skills its object has: its own, its equipped items', the use skill of the item the
	// cast names, or a script cast a use allowed (which this start uses up). Any other is not cast, and neither are
	// the syncs for its handle.
	if (event.IsFromClient()) {
		const bool ownSkill = IsClientSkill(cast.skillID, cast.consumableItemID);
		if (!ownSkill && IsScriptCastAllowed(cast.skillID, cast.optionalTargetID)) {
			m_ScriptCasts.erase(cast.skillID);
		} else if (!ownSkill) {
			if (m_SkippedClientHandles.size() >= SKIPPED_CLIENT_HANDLES_KEPT) m_SkippedClientHandles.clear();
			m_SkippedClientHandles.insert(cast.uiSkillHandle);
			uint32_t heldBack = 0;
			if (GameMessageHandler::IgnoredNoteDue(event.sysAddr, std::chrono::steady_clock::now(), heldBack)) {
				LOG("Skipped StartSkill %u for (%llu) LOT %i: not one of its skills (%u more from this address since the last note)",
					cast.skillID, m_Parent->GetObjectID(), m_Parent->GetLOT(), heldBack);
			}
			return true;
		}
		m_SkippedClientHandles.erase(cast.uiSkillHandle);
	}

	// LWOSkillComponent::msgStartSkill: a start with a skill handle still in progress is dropped
	if (IsSkillPending(cast.uiSkillHandle)) return true;

	// A cast of a temporary skill uses one of its casts (LWOSkillComponent::msgCastSkillHandler)
	UseTemporarySkill(cast.skillID);

	auto* const mission = m_Parent->GetComponent<MissionComponent>();
	if (mission) mission->Progress(eMissionTaskType::USE_SKILL, cast.skillID);

	CDSkillBehaviorTable* skillTable = CDClientManager::GetTable<CDSkillBehaviorTable>();
	const auto behaviorId = skillTable->GetSkillByID(cast.skillID).behaviorID;

	bool success = false;

	if (behaviorId > 0) {
		auto bs = RakNet::BitStream(reinterpret_cast<unsigned char*>(&cast.sBitStream[0]), cast.sBitStream.size(), false);

		success = CastPlayerSkill(behaviorId, cast.uiSkillHandle, bs, cast.optionalTargetID, cast.skillID, cast.iCastType);

		if (success && m_Parent->GetCharacter()) {
			auto* const destroyable = m_Parent->GetComponent<DestroyableComponent>();
			destroyable->SetImagination(destroyable->GetImagination() - skillTable->GetSkillByID(cast.skillID).imaginationcost);
		}
	}

	if (Game::server->GetZoneID() == 1302) return true;

	if (success) {
		// Echo the cast to every other client. A mount's cast (e.g. one its animation fires) comes from its rider's
		// client, which already plays it: leave out the client that sent it, not the caster's own address (a mount has
		// none), as the sync echo does
		auto echoStartSkill = cast.MakeEcho(m_Parent->GetObjectID());
		echoStartSkill.BroadcastExcept(event.IsFromClient() ? event.sysAddr : m_Parent->GetSystemAddress());
	}
	return true;
}

bool SkillComponent::MsgSyncSkill(GameMessages::NetGameMsgEvent<GameMessages::SyncSkill>& event) {
	if (!event.SenderControlsTarget(m_Parent)) return false;
	auto& sync = event.msg;
	// The sync of a start that was not cast (its skill was not the object's)
	if (event.IsFromClient() && IsSkippedClientHandle(sync.uiSkillHandle)) return true;
	auto bs = RakNet::BitStream(reinterpret_cast<unsigned char*>(&sync.sBitStream[0]), sync.sBitStream.size(), false);

	SyncPlayerSkill(sync.uiSkillHandle, sync.uiBehaviorHandle, bs);

	// Echo the sync to every other client
	GameMessages::EchoSyncSkill echo;
	echo.target = m_Parent->GetObjectID();
	echo.bDone = sync.bDone;
	echo.sBitStream = std::move(sync.sBitStream);
	echo.uiBehaviorHandle = sync.uiBehaviorHandle;
	echo.uiSkillHandle = sync.uiSkillHandle;
	echo.BroadcastExcept(event.sysAddr);
	return true;
}

bool SkillComponent::MsgRequestServerProjectileImpact(GameMessages::NetGameMsgEvent<GameMessages::RequestServerProjectileImpact>& event) {
	if (!event.SenderControlsTarget(m_Parent)) return false;
	auto& impact = event.msg;
	auto bs = RakNet::BitStream(reinterpret_cast<unsigned char*>(&impact.sBitStream[0]), impact.sBitStream.size(), false);

	SyncPlayerProjectile(impact.i64LocalID, bs, impact.i64TargetID);
	return true;
}

bool SkillComponent::MsgCasterDead(GameMessages::NetGameMsgEvent<GameMessages::CasterDead>& event) {
	// Only for a caster the server also sees as dead: a client can't cancel a living enemy's attack
	auto* const caster = Game::entityManager->GetEntity(event.msg.i64Caster);
	if (!caster) return true;
	const auto* const destroyable = caster->GetComponent<DestroyableComponent>();
	if (!destroyable || !destroyable->GetIsDead()) return true;
	auto* const skillComponent = caster->GetComponent<SkillComponent>();
	if (skillComponent) skillComponent->EndSkill(event.msg.uiSkillHandle);
	return true;
}

// Currently not actually used for our implementation, however its used right now to get around invisible inventory items in the client.
bool SkillComponent::MsgSelectSkill(GameMessages::NetGameMsgEvent<GameMessages::SelectSkill>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	auto var = m_Parent->GetVar<bool>(u"dlu_first_time_load");
	if (var) {
		m_Parent->SetVar<bool>(u"dlu_first_time_load", false);
		auto* const inventoryComponent = m_Parent->GetComponent<InventoryComponent>();

		if (inventoryComponent) inventoryComponent->FixInvisibleItems();
	}
	return true;
}

bool SkillComponent::MsgPlayEmote(GameMessages::NetGameMsgEvent<GameMessages::PlayEmote>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	const auto emoteID = event.msg.emoteID;
	const auto targetID = event.msg.targetID;
	Entity* const entity = m_Parent;
	LOG_DEBUG("Emote (%i) (%llu)", emoteID, targetID);

	//TODO: If targetID != 0, and we have one of the "perform emote" missions, complete them.

	if (emoteID == 0) return true;
	std::string sAnimationName = "deaded"; //Default name in case we fail to get the emote

	CDEmoteTableTable* emotes = CDClientManager::GetTable<CDEmoteTableTable>();
	if (emotes) {
		CDEmoteTable* emote = emotes->GetEmote(emoteID);
		if (emote) sAnimationName = emote->animationName;
	}

	GameMessages::EmotePlayed msg;
	msg.target = entity->GetObjectID();
	msg.emoteID = emoteID;
	msg.targetID = targetID;      // The emote's target entity or 0 if none
	msg.Send(UNASSIGNED_SYSTEM_ADDRESS);  // Broadcast to all clients

	MissionComponent* missionComponent = entity->GetComponent<MissionComponent>();
	if (!missionComponent) return true;

	if (targetID != LWOOBJID_EMPTY) {
		auto* targetEntity = Game::entityManager->GetEntity(targetID);

		LOG_DEBUG("Emote target found (%d)", targetEntity != nullptr);

		if (targetEntity != nullptr) {
			GameMessages::EmoteReceived received;
			received.senderID = entity->GetObjectID();
			received.emoteID = emoteID;
			targetEntity->HandleMsg(received);
			missionComponent->Progress(eMissionTaskType::EMOTE, emoteID, targetID);
		}
	} else {
		LOG_DEBUG("Target ID is empty, using backup");
		const auto scriptedEntities = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::SCRIPT);

		const auto& referencePoint = entity->GetPosition();

		for (auto* scripted : scriptedEntities) {
			if (Vector3::DistanceSquared(scripted->GetPosition(), referencePoint) > 5.0f * 5.0f) continue;

			GameMessages::EmoteReceived received;
			received.senderID = entity->GetObjectID();
			received.emoteID = emoteID;
			scripted->HandleMsg(received);
			missionComponent->Progress(eMissionTaskType::EMOTE, emoteID, scripted->GetObjectID());
		}
	}
	return true;
}

bool SkillComponent::MsgGetSkills(GameMessages::GetSkills& msg) {
	const auto skills = GetClientSkills();
	msg.skills.assign(skills.begin(), skills.end());
	return true;
}

bool SkillComponent::MsgGetSkillInfo(GameMessages::GetSkillInfo& msg) {
	if (msg.skillID < 0) return true;
	const auto& skill = CDClientManager::GetTable<CDSkillBehaviorTable>()->GetSkillByID(static_cast<uint32_t>(msg.skillID));
	if (skill.skillID != static_cast<uint32_t>(msg.skillID)) return true;
	msg.behaviorID = static_cast<int32_t>(skill.behaviorID);
	msg.imaginationCost = static_cast<int32_t>(skill.imaginationcost);
	msg.cooldownGroup = static_cast<int32_t>(skill.cooldowngroup);
	msg.cooldown = skill.cooldown;
	return true;
}

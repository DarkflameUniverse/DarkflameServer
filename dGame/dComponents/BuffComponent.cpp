#include "BuffComponent.h"
#include "BitStream.h"
#include "CDClientDatabase.h"
#include <stdexcept>
#include "DestroyableComponent.h"
#include "Game.h"
#include "Logger.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "CombatMessages.h"
#include "SkillComponent.h"
#include "ControllablePhysicsComponent.h"
#include "EntityManager.h"
#include "CDClientManager.h"
#include "CDSkillBehaviorTable.h"
#include "TeamManager.h"

#include <algorithm>
#include <cmath>

std::unordered_map<int32_t, std::vector<BuffParameter>> BuffComponent::m_Cache{};

namespace {
	std::map<std::string, std::string> BuffFx = {
		{ "overtime", "OTB_" },
		{ "max_health", "HEALTH_" },
		{ "max_imagination", "IMAGINATION_" },
		{ "max_armor", "ARMOR_" },
		{ "speed", "SPEED_" },
		{ "loot", "LOOT_" }
	};
}

uint32_t BuffComponent::DurationMs(const float durationSecs) {
	return durationSecs > 0.0f ? static_cast<uint32_t>(std::lround(durationSecs * 1000.0f)) : 0;
}

BuffComponent::BuffComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&BuffComponent::OnRemoveTeamBuffs);
}

BuffComponent::~BuffComponent() {
}

void BuffComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	if (!bIsInitialUpdate) return;
	// Buffs counted down to nothing this frame are gone
	const auto count = std::ranges::count_if(m_Buffs, [this](const auto& pair) { return !m_BuffsToRemove.contains(pair.first); });
	outBitStream.Write(count != 0);
	if (count != 0) {
		outBitStream.Write(static_cast<uint32_t>(count));

		for (const auto& [id, buff] : m_Buffs) {
			if (m_BuffsToRemove.contains(id)) continue;
			outBitStream.Write<uint32_t>(id);
			outBitStream.Write(buff.time != 0.0f);
			if (buff.time != 0.0f) outBitStream.Write<uint32_t>(buff.time * 1000.0f);
			outBitStream.Write(buff.cancelOnDeath);
			outBitStream.Write(buff.cancelOnZone);
			outBitStream.Write(buff.cancelOnDamaged);
			outBitStream.Write(buff.cancelOnRemoveBuff);
			outBitStream.Write(buff.cancelOnUi);
			outBitStream.Write(buff.cancelOnLogout);
			outBitStream.Write(buff.cancelOnUnequip);
			outBitStream.Write0(); // Cancel on Damage Absorb Ran Out. Generally false from what I can tell

			outBitStream.Write(buff.addedByTeammate);
			outBitStream.Write(buff.applyOnTeammates);
			if (buff.addedByTeammate) outBitStream.Write(buff.source);

			outBitStream.Write<uint32_t>(buff.refCount);
		}
	}

	outBitStream.Write0(); // something to do with immunity buffs?
}

void BuffComponent::Run(float deltaTime) {
	/**
	 * Loop through all buffs and apply deltaTime to ther time.
	 * If they have expired, remove the buff and break.
	 */
	for (auto& buff : m_Buffs) {
		// For damage buffs
		if (buff.second.tick != 0.0f && buff.second.stacks > 0) {
			buff.second.tickTime -= deltaTime;

			if (buff.second.tickTime <= 0.0f) {
				buff.second.tickTime = buff.second.tick;
				buff.second.stacks--;

				SkillComponent::HandleUnmanaged(buff.second.behaviorID, m_Parent->GetObjectID(), buff.second.source);
			}
		}

		// These are indefinate buffs, don't update them.
		if (buff.second.time == 0.0f) {
			continue;
		}

		buff.second.time -= deltaTime;

		// Runs out whatever its count, as on the client
		if (buff.second.time <= 0.0f) {
			RemoveBuff(buff.first, false, false, true);
		}
	}

	if (m_BuffsToRemove.empty()) return;

	for (const auto& buff : m_BuffsToRemove) {
		m_Buffs.erase(buff);
	}

	m_BuffsToRemove.clear();
}

const std::string& GetFxName(const std::string& buffname) {
	const auto& toReturn = BuffFx[buffname];
	if (toReturn.empty()) {
		LOG_DEBUG("No fx name for %s", buffname.c_str());
	}
	return toReturn;
}

void BuffComponent::ApplyBuffFx(uint32_t buffId, const BuffParameter& buff) {
	std::string fxToPlay;
	const auto& buffName = GetFxName(buff.name);

	if (buffName.empty()) return;

	fxToPlay += std::to_string(buffId);
	LOG_DEBUG("Playing %s %i", fxToPlay.c_str(), buff.effectId);
	GameMessages::PlayFXEffect fx(m_Parent->GetObjectID(), buff.effectId, u"cast", fxToPlay);
	fx.priority = 1.07f;
	fx.serialize = false;
	fx.Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void BuffComponent::RemoveBuffFx(uint32_t buffId, const BuffParameter& buff) {
	std::string fxToPlay;
	const auto& buffName = GetFxName(buff.name);

	if (buffName.empty()) return;

	fxToPlay += std::to_string(buffId);
	LOG_DEBUG("Stopping %s", fxToPlay.c_str());
	GameMessages::StopFXEffect(m_Parent->GetObjectID(), false, fxToPlay).Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void BuffComponent::ApplyBuff(const int32_t id, const float duration, const LWOOBJID source, bool addImmunity,
	bool cancelOnDamaged, bool cancelOnDeath, bool cancelOnLogout, bool cancelOnRemoveBuff,
	bool cancelOnUi, bool cancelOnUnequip, bool cancelOnZone, bool applyOnTeammates, bool addedByTeammate,
	bool useRefCount) {
	// As the client: a dead object takes no buffs, other than a teammate's copy of a team buff. Dead is the death
	// state (smashed and not yet resurrected), not 0 health: a character saved with 0 health is not dead while it
	// loads, so its items add their buffs.
	if (!addedByTeammate) {
		const auto* const destroyable = m_Parent->GetComponent<DestroyableComponent>();
		if (destroyable && destroyable->GetIsDead()) return;
	}

	// Live sent an AddBuff for every add, also of a buff the target already had
	GameMessages::AddBuff addBuff;
	addBuff.target = m_Parent->GetObjectID();
	addBuff.bAddedByTeammate = addedByTeammate;
	addBuff.bApplyOnTeammates = applyOnTeammates;
	addBuff.bCancelOnDamaged = cancelOnDamaged;
	addBuff.bCancelOnDeath = cancelOnDeath;
	addBuff.bCancelOnLogOut = cancelOnLogout;
	addBuff.bCancelOnRemoveBuff = cancelOnRemoveBuff;
	addBuff.bCancelOnUI = cancelOnUi;
	addBuff.bCancelOnUnEquip = cancelOnUnequip;
	addBuff.bCancelOnZone = cancelOnZone;
	addBuff.bIsImmunity = addImmunity;
	addBuff.bUseRefCount = useRefCount;
	// Live named the source only on a teammate's copy of a team buff
	addBuff.i64AddedBy = addedByTeammate ? source : LWOOBJID_EMPTY;
	addBuff.uiBuffID = static_cast<uint32_t>(id);
	addBuff.uiDurationMS = DurationMs(duration);

	const auto existing = m_Buffs.find(id);
	// A buff counted down to nothing stays in m_Buffs until the end of the frame: adding it again adds it anew
	const bool removing = m_BuffsToRemove.erase(id) > 0;
	if (existing != m_Buffs.end() && !removing) {
		auto& buff = existing->second;
		addBuff.Send(UNASSIGNED_SYSTEM_ADDRESS);
		if (buff.fromSave) {
			// Loading: the save still has this buff, and an equipped item (or anything else) adds it again. The add
			// takes the saved one over with a fresh count, so a saved buff and its item's add don't count 2.
			// Its effects were applied with the other saved buffs.
			buff.fromSave = false;
			buff.refCount = 1;
			buff.useRefCount = useRefCount;
			buff.time = duration;
			buff.duration = duration;
			buff.source = source;
			buff.cancelOnDamaged = cancelOnDamaged;
			buff.cancelOnDeath = cancelOnDeath;
			buff.cancelOnLogout = cancelOnLogout;
			buff.cancelOnRemoveBuff = cancelOnRemoveBuff;
			buff.cancelOnUi = cancelOnUi;
			buff.cancelOnUnequip = cancelOnUnequip;
			buff.cancelOnZone = cancelOnZone;
			buff.applyOnTeammates = applyOnTeammates;
			buff.addedByTeammate = addedByTeammate;
			return;
		}
		// As the client: the timer starts over with the duration it was first added with, and the count goes up
		// only when it was first added with use_ref_count (live: buffs 3, 4 and 5)
		if (buff.duration != 0.0f) buff.time = buff.duration;
		if (buff.useRefCount) buff.refCount++;
		return;
	}

	addBuff.Send(UNASSIGNED_SYSTEM_ADDRESS);

	float tick = 0;
	float stacks = 0;
	int32_t behaviorID = 0;

	const auto& parameters = GetBuffParameters(id);
	for (const auto& parameter : parameters) {
		if (parameter.name == "overtime") {
			auto* behaviorTemplateTable = CDClientManager::GetTable<CDSkillBehaviorTable>();

			behaviorID = behaviorTemplateTable->GetSkillByID(parameter.values[0]).behaviorID;
			stacks = static_cast<int32_t>(parameter.values[1]);
			tick = parameter.values[2];
			const auto unknown2 = parameter.values[3]; // Always 0
		}
	}

	ApplyBuffEffect(id);

	Buff buff;
	buff.id = id;
	buff.time = duration;
	buff.tick = tick;
	buff.tickTime = tick;
	buff.stacks = stacks;
	buff.source = source;
	buff.behaviorID = behaviorID;
	buff.cancelOnDamaged = cancelOnDamaged;
	buff.cancelOnDeath = cancelOnDeath;
	buff.cancelOnLogout = cancelOnLogout;
	buff.cancelOnRemoveBuff = cancelOnRemoveBuff;
	buff.cancelOnUi = cancelOnUi;
	buff.cancelOnUnequip = cancelOnUnequip;
	buff.cancelOnZone = cancelOnZone;
	buff.applyOnTeammates = applyOnTeammates;
	buff.addedByTeammate = addedByTeammate;
	buff.refCount = 1;
	buff.useRefCount = useRefCount;
	buff.duration = duration;

	// In place: Run may be walking m_Buffs
	m_Buffs.insert_or_assign(id, buff);

	// Live gave a team buff to each teammate too, as their copy: addedByTeammate, this object as the source,
	// apply_on_teammates off (buffs 9 and 10 in the 2014 captures)
	if (applyOnTeammates && !addedByTeammate) {
		const auto* const team = TeamManager::Instance()->GetTeam(m_Parent->GetObjectID());
		for (const auto member : team ? team->members : std::vector<LWOOBJID>{}) {
			if (member == m_Parent->GetObjectID()) continue;
			auto* const teammate = Game::entityManager->GetEntity(member);
			auto* const teammateBuffs = teammate ? teammate->GetComponent<BuffComponent>() : nullptr;
			if (!teammateBuffs) continue;
			teammateBuffs->ApplyBuff(id, duration, m_Parent->GetObjectID(), addImmunity, cancelOnDamaged, cancelOnDeath,
				cancelOnLogout, cancelOnRemoveBuff, cancelOnUi, cancelOnUnequip, cancelOnZone, false, true, useRefCount);
		}
	}

	auto* parent = GetParent();
	if (!cancelOnDeath) return;

	m_Parent->AddDieCallback([parent, id]() {
		LOG_DEBUG("Removing buff %i because parent died", id);
		if (!parent) return;
		auto* buffComponent = parent->GetComponent<BuffComponent>();
		if (buffComponent) buffComponent->RemoveBuff(id, false, false, true);
		});
}

void BuffComponent::RemoveBuff(const int32_t id, const bool fromUnEquip, const bool removeImmunity, const bool ignoreRefCount,
	const bool fromRemoveBehavior) {
	RemoveBuff(id, fromUnEquip, removeImmunity, ignoreRefCount, fromRemoveBehavior, true);
}

void BuffComponent::RemoveBuff(const int32_t id, const bool fromUnEquip, const bool removeImmunity, const bool ignoreRefCount,
	const bool fromRemoveBehavior, const bool notifyClients) {
	const auto iter = m_Buffs.find(id);

	// If the buff is already scheduled to be removed, don't do it again
	if (iter == m_Buffs.end() || m_BuffsToRemove.contains(id)) return;
	auto& buff = iter->second;

	// As the client: an unequip or a RemoveBuff behavior only counts down a buff added to end that way
	if (fromUnEquip && !buff.cancelOnUnequip) return;
	if (fromRemoveBehavior && !buff.cancelOnRemoveBuff) return;

	// Every count down goes to the clients, which count down the same way
	GameMessages::RemoveBuff removeBuff;
	removeBuff.target = m_Parent->GetObjectID();
	removeBuff.bFromRemoveBehavior = fromRemoveBehavior;
	removeBuff.bFromUnEquip = fromUnEquip;
	removeBuff.bRemoveImmunity = removeImmunity;
	removeBuff.uiBuffID = static_cast<uint32_t>(id);
	if (notifyClients) removeBuff.Send(UNASSIGNED_SYSTEM_ADDRESS);

	if (!ignoreRefCount && --buff.refCount >= 1) {
		LOG_DEBUG("refCount for buff %i is now %i", id, buff.refCount);
		return;
	}

	m_BuffsToRemove.insert(id);

	RemoveBuffEffect(id);
}

bool BuffComponent::HasBuff(int32_t id) {
	return m_Buffs.contains(id) && !m_BuffsToRemove.contains(id);
}

bool BuffComponent::OnRemoveTeamBuffs(GameMessages::RemoveTeamBuffs& msg) {
	std::vector<int32_t> copies;
	for (const auto& [id, buff] : m_Buffs) {
		if (buff.addedByTeammate) copies.push_back(id);
	}
	for (const auto id : copies) RemoveBuff(id, false, false, false, false, false);
	return true;
}

int32_t BuffComponent::GetRefCount(const int32_t id) const {
	const auto it = m_Buffs.find(id);
	return it == m_Buffs.end() || m_BuffsToRemove.contains(id) ? 0 : it->second.refCount;
}

void BuffComponent::SettleSavedBuffs() {
	for (auto& [id, buff] : m_Buffs) {
		buff.fromSave = false;
		buff.useRefCount = false;
	}
}

void BuffComponent::ApplyBuffEffect(int32_t id) {
	const auto& parameters = GetBuffParameters(id);
	for (const auto& parameter : parameters) {
		ApplyBuffFx(id, parameter);
		if (parameter.name == "max_health") {
			const auto maxHealth = parameter.value;

			auto* destroyable = this->GetParent()->GetComponent<DestroyableComponent>();

			if (destroyable == nullptr) return;

			destroyable->SetMaxHealth(destroyable->GetMaxHealth() + maxHealth);
		} else if (parameter.name == "max_armor") {
			const auto maxArmor = parameter.value;

			auto* destroyable = this->GetParent()->GetComponent<DestroyableComponent>();

			if (destroyable == nullptr) return;

			destroyable->SetMaxArmor(destroyable->GetMaxArmor() + maxArmor);
		} else if (parameter.name == "max_imagination") {
			const auto maxImagination = parameter.value;

			auto* destroyable = this->GetParent()->GetComponent<DestroyableComponent>();

			if (destroyable == nullptr) return;

			destroyable->SetMaxImagination(destroyable->GetMaxImagination() + maxImagination);
		} else if (parameter.name == "speed") {
			auto* controllablePhysicsComponent = this->GetParent()->GetComponent<ControllablePhysicsComponent>();
			if (!controllablePhysicsComponent) return;
			const auto speed = parameter.value;
			controllablePhysicsComponent->AddSpeedboost(speed);
		}
	}
}

void BuffComponent::RemoveBuffEffect(int32_t id) {
	const auto& parameters = GetBuffParameters(id);
	for (const auto& parameter : parameters) {
		RemoveBuffFx(id, parameter);
		if (parameter.name == "max_health") {
			const auto maxHealth = parameter.value;

			auto* destroyable = this->GetParent()->GetComponent<DestroyableComponent>();

			if (destroyable == nullptr) return;

			destroyable->SetMaxHealth(destroyable->GetMaxHealth() - maxHealth);
		} else if (parameter.name == "max_armor") {
			const auto maxArmor = parameter.value;

			auto* destroyable = this->GetParent()->GetComponent<DestroyableComponent>();

			if (destroyable == nullptr) return;

			destroyable->SetMaxArmor(destroyable->GetMaxArmor() - maxArmor);
		} else if (parameter.name == "max_imagination") {
			const auto maxImagination = parameter.value;

			auto* destroyable = this->GetParent()->GetComponent<DestroyableComponent>();

			if (destroyable == nullptr) return;

			destroyable->SetMaxImagination(destroyable->GetMaxImagination() - maxImagination);
		} else if (parameter.name == "speed") {
			auto* controllablePhysicsComponent = this->GetParent()->GetComponent<ControllablePhysicsComponent>();
			if (!controllablePhysicsComponent) return;
			const auto speed = parameter.value;
			controllablePhysicsComponent->RemoveSpeedboost(speed);
		}
	}
}

void BuffComponent::RemoveAllBuffs() {
	for (const auto& buff : m_Buffs) {
		RemoveBuffEffect(buff.first);
	}

	m_Buffs.clear();
}

void BuffComponent::Reset() {
	RemoveAllBuffs();
}

void BuffComponent::ReApplyBuffs() {
	for (const auto& buff : m_Buffs) {
		if (m_BuffsToRemove.contains(buff.first)) continue;
		ApplyBuffEffect(buff.first);
	}
}

Entity* BuffComponent::GetParent() const {
	return m_Parent;
}

void BuffComponent::LoadFromSaveData(const tinyxml2::XMLDocument& doc) {
	// Load buffs
	auto* dest = doc.FirstChildElement("obj")->FirstChildElement("dest");

	// Make sure we have a clean buff element.
	auto* buffElement = dest->FirstChildElement("buff");

	// Old character, no buffs to load
	if (buffElement == nullptr) {
		return;
	}

	auto* buffEntry = buffElement->FirstChildElement("b");

	while (buffEntry) {
		int32_t id = buffEntry->IntAttribute("id");
		float t = buffEntry->FloatAttribute("t");
		float tk = buffEntry->FloatAttribute("tk");
		float tt = buffEntry->FloatAttribute("tt");
		int32_t s = buffEntry->FloatAttribute("s");
		LWOOBJID sr = buffEntry->Int64Attribute("sr");
		int32_t b = buffEntry->IntAttribute("b");
		int32_t refCount = buffEntry->IntAttribute("refCount");

		bool cancelOnDamaged = buffEntry->BoolAttribute("cancelOnDamaged");
		bool cancelOnDeath = buffEntry->BoolAttribute("cancelOnDeath");
		bool cancelOnLogout = buffEntry->BoolAttribute("cancelOnLogout");
		bool cancelOnRemoveBuff = buffEntry->BoolAttribute("cancelOnRemoveBuff");
		bool cancelOnUi = buffEntry->BoolAttribute("cancelOnUi");
		bool cancelOnUnequip = buffEntry->BoolAttribute("cancelOnUnequip");
		bool cancelOnZone = buffEntry->BoolAttribute("cancelOnZone");
		bool applyOnTeammates = buffEntry->BoolAttribute("applyOnTeammates");


		Buff buff;
		buff.id = id;
		buff.time = t;
		buff.tick = tk;
		buff.stacks = s;
		buff.source = sr;
		buff.behaviorID = b;
		buff.refCount = refCount;
		buff.tickTime = tt;
		// What was left of it when saved, as the construction gives the client
		buff.duration = t;
		buff.fromSave = true;

		buff.cancelOnDamaged = cancelOnDamaged;
		buff.cancelOnDeath = cancelOnDeath;
		buff.cancelOnLogout = cancelOnLogout;
		buff.cancelOnRemoveBuff = cancelOnRemoveBuff;
		buff.cancelOnUi = cancelOnUi;
		buff.cancelOnUnequip = cancelOnUnequip;
		buff.cancelOnZone = cancelOnZone;
		buff.applyOnTeammates = applyOnTeammates;


		m_Buffs.emplace(id, buff);

		buffEntry = buffEntry->NextSiblingElement("b");
	}
}

void BuffComponent::WriteSaveData(tinyxml2::XMLDocument& doc) {
	// Save buffs
	auto* dest = doc.FirstChildElement("obj")->FirstChildElement("dest");

	// Make sure we have a clean buff element.
	auto* buffElement = dest->FirstChildElement("buff");

	if (buffElement == nullptr) {
		buffElement = doc.NewElement("buff");

		dest->LinkEndChild(buffElement);
	} else {
		buffElement->DeleteChildren();
	}

	for (const auto& [id, buff] : m_Buffs) {
		auto* buffEntry = doc.NewElement("b");
		// TODO: change this if to if (buff.cancelOnZone || buff.cancelOnLogout) handling at some point.  No current way to differentiate between zone transfer and logout.
		if (buff.cancelOnZone) continue;

		buffEntry->SetAttribute("id", id);
		buffEntry->SetAttribute("t", buff.time);
		buffEntry->SetAttribute("tk", buff.tick);
		buffEntry->SetAttribute("tt", buff.tickTime);
		buffEntry->SetAttribute("s", buff.stacks);
		buffEntry->SetAttribute("sr", buff.source);
		buffEntry->SetAttribute("b", buff.behaviorID);
		buffEntry->SetAttribute("refCount", buff.refCount);

		buffEntry->SetAttribute("cancelOnDamaged", buff.cancelOnDamaged);
		buffEntry->SetAttribute("cancelOnDeath", buff.cancelOnDeath);
		buffEntry->SetAttribute("cancelOnLogout", buff.cancelOnLogout);
		buffEntry->SetAttribute("cancelOnRemoveBuff", buff.cancelOnRemoveBuff);
		buffEntry->SetAttribute("cancelOnUi", buff.cancelOnUi);
		buffEntry->SetAttribute("cancelOnUnequip", buff.cancelOnUnequip);
		buffEntry->SetAttribute("cancelOnZone", buff.cancelOnZone);
		buffEntry->SetAttribute("applyOnTeammates", buff.applyOnTeammates);

		buffElement->LinkEndChild(buffEntry);
	}
}

const std::vector<BuffParameter>& BuffComponent::GetBuffParameters(int32_t buffId) {
	const auto& pair = m_Cache.find(buffId);

	if (pair != m_Cache.end()) {
		return pair->second;
	}

	auto query = CDClientDatabase::CreatePreppedStmt("SELECT * FROM BuffParameters WHERE BuffID = ?;");
	query.bind(1, static_cast<int>(buffId));

	auto result = query.execQuery();

	std::vector<BuffParameter> parameters{};

	while (!result.eof()) {
		BuffParameter param;

		param.buffId = buffId;
		param.name = result.getStringField("ParameterName");
		param.value = result.getFloatField("NumberValue");
		param.effectId = result.getIntField("EffectID");

		for (const auto& str : GeneralUtils::SplitString(result.getStringField("StringValue"), ',')) {
			if (str.empty()) continue;
			const auto value = GeneralUtils::TryParse<float>(str);
			if (value) param.values.push_back(value.value());
		}

		parameters.push_back(param);

		result.nextRow();
	}

	m_Cache.insert_or_assign(buffId, parameters);

	return m_Cache.find(buffId)->second;
}

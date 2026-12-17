#include "DestroyableComponent.h"
#include "PetControlComponent.h"
#include "ScriptMessages.h"
#include "CombatMessages.h"
#include "CheatDetection.h"
#include "RacingControlComponent.h"
#include "eReplicaComponentType.h"
#include "LevelProgressionComponent.h"
#include "EconomyLedger.h"
#include "BitStream.h"
#include "Logger.h"
#include "Game.h"
#include "dConfig.h"
#include "CDLootMatrixTable.h"
#include "CDLootTableTable.h"
#include "CDRarityTableTable.h"

#include "Amf3.h"
#include "AmfSerialize.h"
#include "GameMessages.h"
#include "EffectsMessages.h"
#include "PlayerMessages.h"
#include "User.h"
#include "CDClientManager.h"
#include "CDDestructibleComponentTable.h"
#include "CDCurrencyTableTable.h"
#include "EntityManager.h"
#include "QuickBuildComponent.h"
#include "CppScripts.h"
#include "Loot.h"
#include "Character.h"
#include "Spawner.h"
#include "BaseCombatAIComponent.h"
#include "TeamsComponent.h"
#include "BuffComponent.h"
#include "Preconditions.h"
#include "SkillComponent.h"
#include "Item.h"
#include "Amf3.h"

#include <sstream>
#include <algorithm>

#include "MissionComponent.h"
#include "CharacterComponent.h"
#include "PossessableComponent.h"
#include "PossessorComponent.h"
#include "ModelComponent.h"
#include "PhysicsComponent.h"
#include "InventoryComponent.h"
#include "StatusEffectComponent.h"
#include "dZoneManager.h"
#include "WorldConfig.h"
#include "eMissionTaskType.h"
#include "eStateChangeType.h"
#include "eGameActivity.h"
#include <ranges>
#include <tuple>
#include <utility>

#include "CDComponentsRegistryTable.h"
#include "InventoryMessages.h"
#include "Entity.h"
#include "ObjectLoadState.h"
#include "GeneralUtils.h"
#include <set>

namespace {
	// The hardcore settings (worldconfig hardcore_*): read once the zone is set up and again whenever the config reloads
	struct HardcoreSettings {
		bool mode{};
		uint32_t loseUscoreOnDeathPercent{ 10 };
		bool dropInventoryOnDeath{};
		uint32_t uscoreEnemiesMultiplier{ 2 };
		std::set<LOT> excludedItemDrops;
		float uscoreReduction{ 1.0f };
		bool uscoreReduced{};
		std::set<LOT> uscoreReducedLots;
		std::set<LOT> uscoreExcludedEnemies;
		std::set<LWOMAPID> disabledWorlds;
		float coinKeep{};
	};
	HardcoreSettings g_Hardcore;

	template<typename T>
	void ParseDelimSetting(std::set<T>& setting, const std::string_view settingName, const char delim = ',') {
		const auto str = Game::config->GetValue(settingName.data());
		setting.clear();
		for (const auto& strVal : GeneralUtils::SplitString(str, delim)) {
			const auto val = GeneralUtils::TryParse<T>(strVal);
			if (val) {
				setting.insert(val.value());
			}
		}
	}
}

Implementation<bool, const Entity*> DestroyableComponent::IsEnemyImplentation;
Implementation<bool, const Entity*> DestroyableComponent::IsFriendImplentation;

DestroyableComponent::DestroyableComponent(Entity* parent, const int32_t componentID, const bool smashableDefaults) : Component(parent, componentID), m_SmashableDefaults{ smashableDefaults } {
	m_iArmor = 0;
	m_fMaxArmor = 0.0f;
	m_iImagination = 0;
	m_fMaxImagination = 0.0f;
	m_FactionIDs = std::vector<int32_t>();
	m_EnemyFactionIDs = std::vector<int32_t>();
	m_IsSmashable = false;
	m_IsDead = false;
	m_IsSmashed = false;
	m_IsGMImmune = false;
	m_IsShielded = false;
	m_DamageToAbsorb = 0;
	m_IsModuleAssembly = m_Parent->HasComponent(eReplicaComponentType::MODULE_ASSEMBLY);
	m_DirtyThreatList = false;
	m_HasThreats = false;
	m_ExplodeFactor = 1.0f;
	m_iHealth = 0;
	m_fMaxHealth = 0;
	m_AttacksToBlock = 0;
	m_LootMatrixID = 0;
	m_MinCoins = 0;
	m_MaxCoins = 0;
	m_DamageReduction = 0;

	m_ImmuneToBasicAttackCount = 0;
	m_ImmuneToDamageOverTimeCount = 0;
	m_ImmuneToKnockbackCount = 0;
	m_ImmuneToInterruptCount = 0;
	m_ImmuneToSpeedCount = 0;
	m_ImmuneToImaginationGainCount = 0;
	m_ImmuneToImaginationLossCount = 0;
	m_ImmuneToQuickbuildInterruptCount = 0;
	m_ImmuneToPullToPointCount = 0;
	m_DeathBehavior = -1;

	m_DamageCooldownTimer = 0.0f;

	RegisterMsg(&DestroyableComponent::OnGetObjectReportInfo);
	RegisterMsg(&DestroyableComponent::OnSetFaction);
	RegisterMsg(&DestroyableComponent::OnIsDead);
	RegisterMsg(&DestroyableComponent::MsgGetEnemyLootTag);
	RegisterMsg(&DestroyableComponent::MsgSetHealth);
	RegisterMsg(&DestroyableComponent::MsgBelongsToFaction);
	RegisterMsg(&DestroyableComponent::MsgGetHealth);
	RegisterMsg(&DestroyableComponent::MsgSetMaxHealth);
	RegisterMsg(&DestroyableComponent::MsgGetMaxHealth);
	RegisterMsg(&DestroyableComponent::MsgRequestDie);
	RegisterMsg(&DestroyableComponent::MsgSetImmunity);
	RegisterMsg(&DestroyableComponent::MsgIsEnemy);
	RegisterMsg(&DestroyableComponent::MsgSetImagination);
	RegisterMsg(&DestroyableComponent::MsgSetArmor);
	RegisterMsg(&DestroyableComponent::MsgGetMaxArmor);
	RegisterMsg(&DestroyableComponent::MsgGetMaxImagination);
	RegisterMsg(&DestroyableComponent::MsgGetImagination);
	RegisterMsg(&DestroyableComponent::MsgGetFaction);
	RegisterMsg(&DestroyableComponent::MsgModifyFaction);
	RegisterMsg(&DestroyableComponent::MsgGetCurrentLootMatrix);
	RegisterMsg(&DestroyableComponent::MsgGetArmor);
	RegisterMsg(&DestroyableComponent::MsgRequestSmashPlayer);
	RegisterMsg(&DestroyableComponent::MsgRequestResurrect);
	RegisterMsg(&DestroyableComponent::MsgResurrect);
	RegisterMsg(&DestroyableComponent::MsgDropClientLoot);
}

// The DestructibleComponent row (a character's stats come from its save after this): stats, loot and coins, then the
// row's factionList. A destroyable the loader adds to a model or quickbuild has no row and live's defaults instead.
void DestroyableComponent::LoadDataFromTemplate() {
	if (m_SmashableDefaults) {
		// Live: health 1 / 1.0, armor 1 / 0, faction -1, smashable (AG LOT 7804, LOTs 14 and 8069 on a property)
		SetMaxHealth(1.0f);
		SetHealth(1);
		SetArmor(1);
		SetFaction(-1, true);
		SetIsSmashable(true);
		return;
	}

	if (m_ComponentID <= 0) return;

	auto* const destCompTable = CDClientManager::GetTable<CDDestructibleComponentTable>();
	const auto componentID = m_ComponentID;
	std::vector<CDDestructibleComponent> destCompData = destCompTable->Query([componentID](const CDDestructibleComponent& entry) { return (entry.id == componentID); });
	if (destCompData.empty()) return;

	if (!m_Parent->GetCharacter()) {
		// A race car's destroyable has 60 imagination
		const bool isRacingCar = CDClientManager::GetTable<CDComponentsRegistryTable>()->GetByIDAndType(m_Parent->GetLOT(), eReplicaComponentType::RACING_STATS) > 0;
		if (isRacingCar) {
			destCompData[0].imagination = 60;
		}

		SetHealth(destCompData[0].life);
		SetImagination(destCompData[0].imagination);
		SetArmor(destCompData[0].armor);

		SetMaxHealth(destCompData[0].life);
		SetMaxImagination(destCompData[0].imagination);
		SetMaxArmor(destCompData[0].armor);
		SetDeathBehavior(destCompData[0].death_behavior);

		SetIsSmashable(GetIsSmashable() || destCompData[0].isSmashable);
		SetIsNPC(destCompData[0].isnpc);
		SetAttackPriority(destCompData[0].attack_priority);

		SetLootMatrixID(destCompData[0].LootMatrixIndex);
		SetCurrencyIndex(destCompData[0].CurrencyIndex);
		Loot::CacheMatrix(destCompData[0].LootMatrixIndex);

		// Now get currency information
		const uint32_t npcMinLevel = destCompData[0].level;
		const uint32_t currencyIndex = destCompData[0].CurrencyIndex;

		CDCurrencyTableTable* const currencyTable = CDClientManager::GetTable<CDCurrencyTableTable>();
		const std::vector<CDCurrencyTable> currencyValues = currencyTable->Query([currencyIndex, npcMinLevel](const CDCurrencyTable& entry) { return (entry.currencyIndex == currencyIndex && entry.npcminlevel == npcMinLevel); });

		if (!currencyValues.empty()) {
			// Set the coins
			SetMinCoins(currencyValues[0].minvalue);
			SetMaxCoins(currencyValues[0].maxvalue);
		}
	}

	AddTemplateFactions(destCompData[0].factionList);
}

// The level config (LWODestroyableComponent::LoadConfigData reads it for every destroyable): is_smashable,
// set_faction / override_faction and the smashable loot matrix
void DestroyableComponent::LoadConfigData() {
	const auto enemyPrecondition = m_Parent->GetVarAsString(u"EnemyPrecondition");
	if (!enemyPrecondition.empty()) m_EnemyPrecondition = std::make_unique<PreconditionExpression>(enemyPrecondition);

	const bool isSmashable = m_Parent->GetVarAs<int32_t>(u"is_smashable") != 0;
	const bool isCharacter = m_Parent->GetCharacter() != nullptr;
	if (!isCharacter) {
		// The client ORs the database smashable and the level's
		SetIsSmashable(GetIsSmashable() || isSmashable);

		if (!m_SmashableDefaults && m_ComponentID <= 0 && isSmashable) {
			// A smashable object without a DestructibleComponent row
			SetHealth(1);
			SetArmor(0);

			SetMaxHealth(1);
			SetMaxArmor(0);

			SetIsSmashable(true);
			AddFaction(-1);
			AddFaction(6); //Smashables

			// A race car has 60 imagination, other entities defaults to 0.
			const bool isRacingCar = CDClientManager::GetTable<CDComponentsRegistryTable>()->GetByIDAndType(m_Parent->GetLOT(), eReplicaComponentType::RACING_STATS) > 0;
			SetImagination(isRacingCar ? 60 : 0);
			SetMaxImagination(isRacingCar ? 60 : 0);
		}
	}

	// Level files can replace the factions with set_faction, unless override_faction is 0
	const auto levelFactions = GetLevelFactions(*m_Parent);
	if (levelFactions && !levelFactions->empty()) {
		SetFaction(levelFactions->front(), true);
		for (const auto faction : *levelFactions | std::views::drop(1)) AddFaction(faction, true);
	}

	// Level files can give a smashable its own loot matrix in place of the template's
	const auto levelLootMatrix = GetLevelLootMatrix(*m_Parent);
	if (!isCharacter && levelLootMatrix) {
		SetLootMatrixID(levelLootMatrix.value());
		Loot::CacheMatrix(levelLootMatrix.value());
	}
}

DestroyableComponent::~DestroyableComponent() {
	PhysicsComponent::RemoveNavmeshObstacle(m_NavmeshObstacle);
}

bool DestroyableComponent::CutsNavmesh(const Entity& entity) {
	if (entity.IsPlayer() || entity.GetVarAs<int32_t>(u"SmashableDoesNotCutNavmesh") != 0) return false;
	if (!entity.HasComponent(eReplicaComponentType::SIMPLE_PHYSICS)) return false;
	for (const auto type : { eReplicaComponentType::CONTROLLABLE_PHYSICS, eReplicaComponentType::MOVEMENT_AI, eReplicaComponentType::MOVING_PLATFORM, eReplicaComponentType::QUICK_BUILD }) {
		if (entity.HasComponent(type)) return false;
	}
	return true;
}

void DestroyableComponent::Startup() {
	if (!m_IsDead && CutsNavmesh(*m_Parent)) m_NavmeshObstacle = PhysicsComponent::AddNavmeshObstacle(*m_Parent, m_Parent->GetPosition(), m_Parent->GetRotation());
}

void DestroyableComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	if (bIsInitialUpdate) {
		outBitStream.Write1(); // always write these on construction
		outBitStream.Write(m_ImmuneToBasicAttackCount);
		outBitStream.Write(m_ImmuneToDamageOverTimeCount);
		outBitStream.Write(m_ImmuneToKnockbackCount);
		outBitStream.Write(m_ImmuneToInterruptCount);
		outBitStream.Write(m_ImmuneToSpeedCount);
		outBitStream.Write(m_ImmuneToImaginationGainCount);
		outBitStream.Write(m_ImmuneToImaginationLossCount);
		outBitStream.Write(m_ImmuneToQuickbuildInterruptCount);
		outBitStream.Write(m_ImmuneToPullToPointCount);
	}

	outBitStream.Write(m_DirtyHealth || bIsInitialUpdate);
	if (m_DirtyHealth || bIsInitialUpdate) {
		outBitStream.Write(m_iHealth);
		outBitStream.Write(m_fMaxHealth);
		outBitStream.Write(m_iArmor);
		outBitStream.Write(m_fMaxArmor);
		outBitStream.Write(m_iImagination);
		outBitStream.Write(m_fMaxImagination);

		outBitStream.Write(m_DamageToAbsorb);
		outBitStream.Write(IsImmune());
		outBitStream.Write(m_IsGMImmune);
		outBitStream.Write(m_IsShielded);

		outBitStream.Write(m_fMaxHealth);
		outBitStream.Write(m_fMaxArmor);
		outBitStream.Write(m_fMaxImagination);

		outBitStream.Write<uint32_t>(m_FactionIDs.size());
		for (size_t i = 0; i < m_FactionIDs.size(); ++i) {
			outBitStream.Write(m_FactionIDs[i]);
		}

		outBitStream.Write(m_IsSmashable);

		if (bIsInitialUpdate) {
			outBitStream.Write(m_IsDead);
			outBitStream.Write(m_IsSmashed);

			if (m_IsSmashable) {
				outBitStream.Write(m_IsModuleAssembly);
				outBitStream.Write(m_ExplodeFactor != 1.0f);
				if (m_ExplodeFactor != 1.0f) outBitStream.Write(m_ExplodeFactor);
			}
		}
		// A construction goes to one client; the players already watching still need a waiting change
		if (!bIsInitialUpdate) m_DirtyHealth = false;
	}

	outBitStream.Write(m_DirtyThreatList || bIsInitialUpdate);
	if (m_DirtyThreatList || bIsInitialUpdate) {
		outBitStream.Write(m_HasThreats);
		if (!bIsInitialUpdate) m_DirtyThreatList = false;
	}
}

void DestroyableComponent::Run(float deltaTime) {
	m_DamageCooldownTimer -= deltaTime;
}

void DestroyableComponent::LoadFromSaveData(const tinyxml2::XMLDocument& doc) {
	auto* dest = doc.FirstChildElement("obj")->FirstChildElement("dest");
	if (!dest) {
		LOG("Failed to find dest tag!");
		return;
	}


	dest->QueryAttribute("hc", &m_iHealth);
	dest->QueryAttribute("hm", &m_fMaxHealth);
	dest->QueryAttribute("im", &m_fMaxImagination);
	dest->QueryAttribute("ic", &m_iImagination);
	dest->QueryAttribute("ac", &m_iArmor);
	dest->QueryAttribute("am", &m_fMaxArmor);
	m_DirtyHealth = true;
}

void DestroyableComponent::WriteSaveData(tinyxml2::XMLDocument& doc) {
	tinyxml2::XMLElement* dest = doc.FirstChildElement("obj")->FirstChildElement("dest");
	if (!dest) {
		LOG("Failed to find dest tag!");
		return;
	}

	auto* buffComponent = m_Parent->GetComponent<BuffComponent>();

	if (buffComponent != nullptr) {
		buffComponent->WriteSaveData(doc);
	}

	dest->SetAttribute("hc", m_iHealth);
	dest->SetAttribute("hm", m_fMaxHealth);
	dest->SetAttribute("im", m_fMaxImagination);
	dest->SetAttribute("ic", m_iImagination);
	dest->SetAttribute("ac", m_iArmor);
	dest->SetAttribute("am", m_fMaxArmor);
}

void DestroyableComponent::SetHealth(int32_t value) {
	m_DirtyHealth = true;

	// Health lost counts as damage taken; healing counts where it is applied (Heal)
	auto* characterComponent = m_Parent->GetComponent<CharacterComponent>();
	if (characterComponent != nullptr && value < m_iHealth) {
		characterComponent->TrackHealthDelta(value - m_iHealth);
	}

	// Live wrote an enemy's combat AI block (its state and target as they were) in the update that took its health
	// to 0, changed or not
	if (value == 0 && m_iHealth > 0) {
		auto* const combatAI = m_Parent->GetComponent<BaseCombatAIComponent>();
		if (combatAI) combatAI->RewriteStateAndTarget();
	}

	const auto before = GetStatsBefore();
	m_iHealth = value;

	FireTriggersIfNeeded(before);
}

void DestroyableComponent::SetMaxHealth(float value, bool playAnim) {
	m_DirtyHealth = true;
	// Used for playAnim if opted in for.
	int32_t difference = static_cast<int32_t>(std::abs(m_fMaxHealth - value));
	m_fMaxHealth = value;

	if (m_iHealth > m_fMaxHealth) {
		m_iHealth = m_fMaxHealth;
	}

	if (playAnim) {
		// Now update the player bar
		auto* characterComponent = m_Parent->GetComponent<CharacterComponent>();
		if (!characterComponent) return;

		AMFArrayValue args;
		args.Insert("amount", std::to_string(difference));
		args.Insert("type", "health");

		GameMessages::UIMessageServerToSingleClient uiMessage;
		uiMessage.target = m_Parent->GetObjectID();
		uiMessage.strMessageName = "MaxPlayerBarUpdate";
		uiMessage.args = std::move(args);
		uiMessage.SendToClient(characterComponent->GetSystemAddress());
	}

	Game::entityManager->SerializeEntity(m_Parent);
}

void DestroyableComponent::SetArmor(int32_t value) {
	m_DirtyHealth = true;

	const auto before = GetStatsBefore();
	m_iArmor = value;

	FireTriggersIfNeeded(before);
}

void DestroyableComponent::FireTriggersIfNeeded(const StatsBefore& before) {
	if (before.wasDead || m_HoldStatTriggers) return;

	m_HoldStatTriggers = true;
	GameMessages::CheckTriggersAndFireIfNeeded check;
	using Trigger = GameMessages::CheckTriggersAndFireIfNeeded;
	for (const auto& [type, old, now, max] : {
		std::tuple{ Trigger::Health, before.health, m_iHealth, m_fMaxHealth },
		std::tuple{ Trigger::Armor, before.armor, m_iArmor, m_fMaxArmor },
		std::tuple{ Trigger::Imagination, before.imagination, m_iImagination, m_fMaxImagination } }) {
		check.triggerType = type;
		check.param1 = old;
		check.param2 = now;
		check.param3 = static_cast<int32_t>(max);
		m_Parent->HandleMsg(check);
	}
	m_HoldStatTriggers = false;
}

void DestroyableComponent::SetMaxArmor(float value, bool playAnim) {
	m_DirtyHealth = true;
	m_fMaxArmor = value;

	if (m_iArmor > m_fMaxArmor) {
		m_iArmor = m_fMaxArmor;
	}

	if (playAnim) {
		// Now update the player bar
		auto* characterComponent = m_Parent->GetComponent<CharacterComponent>();
		if (!characterComponent) return;

		AMFArrayValue args;
		args.Insert("amount", std::to_string(value));
		args.Insert("type", "armor");

		GameMessages::UIMessageServerToSingleClient uiMessage;
		uiMessage.target = m_Parent->GetObjectID();
		uiMessage.strMessageName = "MaxPlayerBarUpdate";
		uiMessage.args = std::move(args);
		uiMessage.SendToClient(characterComponent->GetSystemAddress());
	}

	Game::entityManager->SerializeEntity(m_Parent);
}

void DestroyableComponent::SetImagination(int32_t value) {
	m_DirtyHealth = true;

	// Imagination spent counts as used; restoring counts where it is applied (Imagine)
	auto* characterComponent = m_Parent->GetComponent<CharacterComponent>();
	if (characterComponent != nullptr && value < m_iImagination) {
		characterComponent->TrackImaginationDelta(value - m_iImagination);
	}

	const auto before = GetStatsBefore();
	m_iImagination = value;

	FireTriggersIfNeeded(before);
}

void DestroyableComponent::SetMaxImagination(float value, bool playAnim) {
	m_DirtyHealth = true;
	// Used for playAnim if opted in for.
	int32_t difference = static_cast<int32_t>(std::abs(m_fMaxImagination - value));
	m_fMaxImagination = value;

	if (m_iImagination > m_fMaxImagination) {
		m_iImagination = m_fMaxImagination;
	}

	if (playAnim) {
		// Now update the player bar
		auto* characterComponent = m_Parent->GetComponent<CharacterComponent>();
		if (!characterComponent) return;

		AMFArrayValue args;
		args.Insert("amount", std::to_string(difference));
		args.Insert("type", "imagination");

		GameMessages::UIMessageServerToSingleClient uiMessage;
		uiMessage.target = m_Parent->GetObjectID();
		uiMessage.strMessageName = "MaxPlayerBarUpdate";
		uiMessage.args = std::move(args);
		uiMessage.SendToClient(characterComponent->GetSystemAddress());
	}
	Game::entityManager->SerializeEntity(m_Parent);
}

void DestroyableComponent::SetDamageToAbsorb(int32_t value) {
	m_DirtyHealth = true;
	m_DamageToAbsorb = value;
}

void DestroyableComponent::SetDamageReduction(int32_t value) {
	m_DirtyHealth = true;
	m_DamageReduction = value;
}

void DestroyableComponent::AddDamageReduction(const int32_t value) {
	SetDamageReduction(std::max(m_DamageReduction + value, 0));
}

void DestroyableComponent::RemoveDamageReduction(const int32_t value) {
	SetDamageReduction(std::max(m_DamageReduction - value, 0));
}

void DestroyableComponent::SetIsImmune(bool value) {
	m_DirtyHealth = true;
	m_ImmuneToBasicAttackCount = value ? 1 : 0;
}

void DestroyableComponent::SetIsGMImmune(bool value) {
	m_DirtyHealth = true;
	m_IsGMImmune = value;
}

void DestroyableComponent::SetIsShielded(bool value) {
	m_DirtyHealth = true;
	m_IsShielded = value;
}

void DestroyableComponent::AddTemplateFactions(const std::string& factionList) {
	// The client (LWODestroyableComponent::LoadDataFromTemplate) and live took the factions from the row's factionList,
	// -1 included (live replicated it as [-1]); the faction column is not used.
	std::stringstream ss(factionList);
	std::string token;

	while (std::getline(ss, token, ',')) {
		const auto faction = GeneralUtils::TryParse<int32_t>(token);
		if (faction) AddFaction(faction.value(), faction.value() == -1);
	}
}

void DestroyableComponent::AddFaction(const int32_t factionID, const bool ignoreChecks) {
	// Ignore factionID -1
	if (factionID == -1 && !ignoreChecks) return;

	// if we already have that faction, don't add it again
	if (std::find(m_FactionIDs.begin(), m_FactionIDs.end(), factionID) != m_FactionIDs.end()) return;

	m_FactionIDs.push_back(factionID);
	m_DirtyHealth = true;

	auto query = CDClientDatabase::CreatePreppedStmt(
		"SELECT enemyList FROM Factions WHERE faction = ?;");
	query.bind(1, static_cast<int>(factionID));

	auto result = query.execQuery();

	if (result.eof()) return;

	if (result.fieldIsNull("enemyList")) return;

	const auto* list_string = result.getStringField("enemyList");

	std::stringstream ss(list_string);
	std::string token;

	while (std::getline(ss, token, ',')) {
		if (token.empty()) continue;

		auto id = std::stoi(token);

		auto exclude = std::find(m_FactionIDs.begin(), m_FactionIDs.end(), id) != m_FactionIDs.end();

		if (!exclude) {
			exclude = std::find(m_EnemyFactionIDs.begin(), m_EnemyFactionIDs.end(), id) != m_EnemyFactionIDs.end();
		}

		if (exclude) {
			continue;
		}

		AddEnemyFaction(id);
	}

	result.finalize();
}

bool DestroyableComponent::IsEnemy(const Entity* other) const {
	if (IsEnemyImplentation.ExecuteWithDefault(other, false)) return true;
	if (m_Parent->IsPlayer() && other->IsPlayer()) {
		// The character component decides: both with PvP on, not itself, not on the same minigame team
		const auto* const thisCharacterComponent = m_Parent->GetComponent<CharacterComponent>();
		return thisCharacterComponent && thisCharacterComponent->IsPvpTarget(*other);
	}
	const auto* otherDestroyableComponent = other->GetComponent<DestroyableComponent>();
	// An object with enemy preconditions is an enemy unless this one meets them; factions don't count then
	if (otherDestroyableComponent && otherDestroyableComponent->GetEnemyPrecondition()) {
		return !otherDestroyableComponent->GetEnemyPrecondition()->Check(m_Parent);
	}
	// The other's factions as it answers GetFaction (its script may answer for it); no answer is no enemy
	const auto otherFactions = FactionsOf(*other);
	if (!otherFactions) return false;
	const auto has = [](const std::vector<int32_t>& list, const int32_t faction) { return std::ranges::find(list, faction) != list.end(); };
	// -1 in either set, or a shared faction, is never an enemy
	if (has(m_FactionIDs, -1) || has(*otherFactions, -1)) return false;
	for (const auto faction : *otherFactions) {
		if (has(m_FactionIDs, faction)) return false;
	}
	for (const auto faction : *otherFactions) {
		if (has(m_EnemyFactionIDs, faction)) return true;
	}
	return false;
}

bool DestroyableComponent::IsFriend(const Entity* other) const {
	if (IsFriendImplentation.ExecuteWithDefault(other, false)) return true;
	const auto otherFactions = FactionsOf(*other);
	if (!otherFactions) return false;
	for (const auto enemyFaction : m_EnemyFactionIDs) {
		if (std::ranges::find(*otherFactions, enemyFaction) != otherFactions->end()) return false;
	}
	return true;
}

std::optional<std::vector<int32_t>> DestroyableComponent::FactionsOf(const Entity& other) {
	GameMessages::GetFaction faction;
	faction.target = other.GetObjectID();
	if (!const_cast<Entity&>(other).HandleMsg(faction)) return std::nullopt;
	return faction.factionList;
}

void DestroyableComponent::AddEnemyFaction(int32_t factionID) {
	m_EnemyFactionIDs.push_back(factionID);
}


void DestroyableComponent::SetIsSmashable(bool value) {
	m_DirtyHealth = true;
	m_IsSmashable = value;
}

void DestroyableComponent::SetAttacksToBlock(const uint32_t value) {
	m_AttacksToBlock = value;
}

bool DestroyableComponent::IsImmune() const {
	return m_IsGMImmune || m_ImmuneToBasicAttackCount > 0;
}

bool DestroyableComponent::IsCooldownImmune() const {
	return m_DamageCooldownTimer > 0.0f;
}

bool DestroyableComponent::IsKnockbackImmune() const {
	auto* characterComponent = m_Parent->GetComponent<CharacterComponent>();

	// Quickbuild interrupt immunity comes from Immunity behaviors, e.g. the 5 item Assembly rank 2 and 3 set skill (584)
	if (characterComponent != nullptr && characterComponent->GetCurrentActivity() == eGameActivity::QUICKBUILDING && GetImmuneToQuickbuildInterrupt()) {
		return true;
	}

	return IsImmune() || m_IsShielded || m_AttacksToBlock > 0;
}

bool DestroyableComponent::HasFaction(int32_t factionID) const {
	return std::find(m_FactionIDs.begin(), m_FactionIDs.end(), factionID) != m_FactionIDs.end();
}

LWOOBJID DestroyableComponent::GetKillerID() const {
	return m_KillerID;
}

Entity* DestroyableComponent::GetKiller() const {
	return Game::entityManager->GetEntity(m_KillerID);
}

void DestroyableComponent::Heal(const uint32_t health) {
	auto current = static_cast<uint32_t>(GetHealth());
	const auto max = static_cast<uint32_t>(GetMaxHealth());

	current += health;

	current = std::min(current, max);

	const auto before = GetHealth();
	SetHealth(current);

	auto* characterComponent = m_Parent->GetComponent<CharacterComponent>();
	if (characterComponent) characterComponent->TrackHealthDelta(GetHealth() - before);

	Game::entityManager->SerializeEntity(m_Parent);
}


void DestroyableComponent::Imagine(const int32_t deltaImagination) {
	auto current = static_cast<int32_t>(GetImagination());
	const auto max = static_cast<int32_t>(GetMaxImagination());

	current += deltaImagination;

	current = std::min(current, max);

	if (current < 0) {
		current = 0;
	}

	const auto before = GetImagination();
	SetImagination(current);

	// What was restored, 0 included (live sent TotalImaginationRestored 0 for a power-up picked up when full)
	auto* characterComponent = m_Parent->GetComponent<CharacterComponent>();
	if (characterComponent && deltaImagination > 0) characterComponent->TrackImaginationDelta(GetImagination() - before);

	Game::entityManager->SerializeEntity(m_Parent);
}


void DestroyableComponent::Repair(const uint32_t armor) {
	auto current = static_cast<uint32_t>(GetArmor());
	const auto max = static_cast<uint32_t>(GetMaxArmor());

	current += armor;

	current = std::min(current, max);

	const auto before = GetArmor();
	SetArmor(current);

	// What was repaired, 0 included (live sent TotalArmorRepaired 0 when the armor was already full)
	auto* characterComponent = m_Parent->GetComponent<CharacterComponent>();
	if (characterComponent) characterComponent->TrackArmorDelta(GetArmor() - before);

	Game::entityManager->SerializeEntity(m_Parent);
}


float DeathDirection::DegreesToRadians(const float degrees) {
	constexpr double PI_AS_FLOAT = static_cast<double>(3.14159265358979323846f);
	return static_cast<float>(static_cast<double>(degrees) * PI_AS_FLOAT / 180.0);
}

void DestroyableComponent::Damage(uint32_t damage, const LWOOBJID source, uint32_t skillID, bool echo, const DeathDirection& deathDirection) {
	if (GetHealth() <= 0) {
		return;
	}

	if (IsImmune() || IsCooldownImmune()) {
		LOG_DEBUG("Target targetEntity %llu is immune!", m_Parent->GetObjectID());
		return;
	}

	if (m_AttacksToBlock > 0) {
		m_AttacksToBlock--;

		return;
	}

	// Client does the same check, so we're doing it too
	auto* const modelComponent = m_Parent->GetComponent<ModelComponent>();
	if (modelComponent) {
		modelComponent->OnHit(source);
		// Don't actually deal the damage so the model doesn't die
		return;
	}

	// The first player to damage it has the loot rights on it
	if (m_LootTagOwner == LWOOBJID_EMPTY) {
		const auto* const attacker = Game::entityManager->GetEntity(source);
		const auto* const owner = attacker ? attacker->GetOwner() : nullptr;
		if (owner && owner->IsPlayer()) m_LootTagOwner = owner->GetObjectID();
	}

	// If this entity has damage reduction, reduce the damage to a minimum of 1
	if (m_DamageReduction > 0 && damage > 0) {
		if (damage > m_DamageReduction) {
			damage -= m_DamageReduction;
		} else {
			damage = 1;
		}
	}

	const auto sourceDamage = damage;

	auto absorb = static_cast<uint32_t>(GetDamageToAbsorb());
	auto armor = static_cast<uint32_t>(GetArmor());
	auto health = static_cast<uint32_t>(GetHealth());

	const auto absorbDamage = std::min(damage, absorb);

	damage -= absorbDamage;
	absorb -= absorbDamage;

	const auto armorDamage = std::min(damage, armor);

	damage -= armorDamage;
	armor -= armorDamage;

	health -= std::min(damage, health);

	SetDamageToAbsorb(absorb);
	// One hit is one stat update: the triggers are checked once, after armor and health
	const auto before = GetStatsBefore();
	const auto holding = std::exchange(m_HoldStatTriggers, true);
	SetArmor(armor);
	SetHealth(health);
	m_HoldStatTriggers = holding;
	FireTriggersIfNeeded(before);
	SetIsShielded(absorb > 0);

	// Dismount on the possessable hit
	auto possessable = m_Parent->GetComponent<PossessableComponent>();
	if (possessable && possessable->GetDepossessOnHit()) {
		possessable->Dismount();
	}

	// Dismount on the possessor hit
	auto possessor = m_Parent->GetComponent<PossessorComponent>();
	if (possessor) {
		auto possessableId = possessor->GetPossessable();
		if (possessableId != LWOOBJID_EMPTY) {
			auto possessable = Game::entityManager->GetEntity(possessableId);
			if (possessable) {
				possessor->Dismount(possessable);
			}
		}
	}

	if (m_Parent->GetLOT() != 1) {
		echo = true;
	}

	if (echo) {
		Game::entityManager->SerializeEntity(m_Parent);
	}

	auto* attacker = Game::entityManager->GetEntity(source);
	m_Parent->OnHit(attacker);
	m_Parent->OnHitOrHealResult(attacker, sourceDamage);
	NotifySubscribers(attacker, sourceDamage);

	for (const auto& cb : m_OnHitCallbacks) {
		cb(attacker);
	}

	if (health != 0) {
		auto* combatComponent = m_Parent->GetComponent<BaseCombatAIComponent>();

		if (combatComponent != nullptr) {
			combatComponent->Taunt(source, sourceDamage * 10); // * 10 is arbatrary
		}

		return;
	}

	// A race car brought down (a missile) is wrecked as the race wrecks it when its client asks (RequestDie): it
	// comes back at its last reset, not smashed for good
	if (WreckIfRaceCar()) return;

	Smash(source, eKillType::VIOLENT, u"", skillID, deathDirection);
}

bool DestroyableComponent::WreckIfRaceCar() {
	auto* const possessable = m_Parent->GetComponent<PossessableComponent>();
	if (!possessable) return false;
	auto* const race = RacingControlComponent::Of(Game::zoneManager->GetZoneControlObject());
	if (!race) return false;
	if (!race->IsRacingVehicle(m_Parent->GetObjectID())) return false;
	auto* const driver = Game::entityManager->GetEntity(possessable->GetPossessor());
	if (!driver) return false;
	race->OnRequestDie(driver);
	return true;
}

void DestroyableComponent::Subscribe(LWOOBJID scriptObjId, CppScripts::Script* scriptToAdd) {
	m_SubscribedScripts.insert(std::make_pair(scriptObjId, scriptToAdd));
	LOG_DEBUG("Added script %llu to entity %llu", scriptObjId, m_Parent->GetObjectID());
	LOG_DEBUG("Number of subscribed scripts %i", m_SubscribedScripts.size());
}

void DestroyableComponent::Unsubscribe(LWOOBJID scriptObjId) {
	auto foundScript = m_SubscribedScripts.find(scriptObjId);
	if (foundScript != m_SubscribedScripts.end()) {
		m_SubscribedScripts.erase(foundScript);
		LOG_DEBUG("Removed script %llu from entity %llu", scriptObjId, m_Parent->GetObjectID());
	} else {
		LOG_DEBUG("Tried to remove a script for Entity %llu but script %llu didnt exist", m_Parent->GetObjectID(), scriptObjId);
	}
	LOG_DEBUG("Number of subscribed scripts %i", m_SubscribedScripts.size());
}

void DestroyableComponent::NotifySubscribers(Entity* attacker, uint32_t damage) {
	for (auto script : m_SubscribedScripts) {
		script.second->NotifyHitOrHealResult(m_Parent, attacker, damage);
	}
}

void DestroyableComponent::Smash(const LWOOBJID source, const eKillType killType, const std::u16string& deathType, uint32_t skillID, const DeathDirection& deathDirection) {
	if (m_IsDead) return;

	//check if hardcore mode is enabled
	if (g_Hardcore.mode) {
		DoHardcoreModeDrops(source);
	}

	if (m_iHealth > 0) {
		SetArmor(0);
		SetHealth(0);

		Game::entityManager->SerializeEntity(m_Parent);
	}

	m_IsDead = true;
	m_KillerID = source;

	auto* owner = Game::entityManager->GetEntity(source);

	// Where players die and what killed them (the killer itself, not whoever owns it; 0 when it is already gone)
	if (m_Parent->IsPlayer()) {
		EconomyLedger::RecordMapEvent(IEconomyLedger::eMapEvent::PLAYER_DEATHS, owner ? owner->GetLOT() : 0, m_Parent->GetPosition(), 1, m_Parent);
	}

	if (owner != nullptr) {
		owner = owner->GetOwner(); // If the owner is overwritten, we collect that here

		const auto* const team = TeamsComponent::GetTeam(owner);

		const auto isEnemy = m_Parent->GetComponent<BaseCombatAIComponent>() != nullptr;

		auto* inventoryComponent = owner->GetComponent<InventoryComponent>();

		if (inventoryComponent != nullptr && isEnemy) {
			inventoryComponent->TriggerPassiveAbility(PassiveAbilityTrigger::EnemySmashed, m_Parent);
		}

		if (isEnemy && owner->IsPlayer()) {
			EconomyLedger::RecordMapEvent(IEconomyLedger::eMapEvent::ENEMY_KILLS, m_Parent->GetLOT(), m_Parent->GetPosition(), 1, owner);
		} else if (owner->IsPlayer() && !m_Parent->IsPlayer()) {
			EconomyLedger::RecordMapEvent(IEconomyLedger::eMapEvent::SMASHABLES_SMASHED, m_Parent->GetLOT(), m_Parent->GetPosition(), 1, owner);
		}

		auto* missions = owner->GetComponent<MissionComponent>();

		if (missions != nullptr) {
			if (team != nullptr) {
				for (const auto memberId : team->GetMembers()) {
					auto* member = Game::entityManager->GetEntity(memberId);

					if (member == nullptr) continue;

					auto* memberMissions = member->GetComponent<MissionComponent>();

					if (memberMissions == nullptr) continue;

					memberMissions->Progress(eMissionTaskType::SMASH, m_Parent->GetLOT());
					memberMissions->Progress(eMissionTaskType::USE_SKILL, m_Parent->GetLOT(), skillID);
				}
			} else {
				missions->Progress(eMissionTaskType::SMASH, m_Parent->GetLOT());
				missions->Progress(eMissionTaskType::USE_SKILL, m_Parent->GetLOT(), skillID);
			}
		}
	}

	const auto isPlayer = m_Parent->IsPlayer();

	GameMessages::Die die;
	die.target = m_Parent->GetObjectID();
	// Live never set client_death, players included (19,428 Die in the live captures). The client only uses it to
	// match a death it already predicted locally (LWODestroyableComponent::msgDie).
	die.bClientDeath = false;
	die.bSpawnLoot = true;
	die.deathType = deathType;
	die.directionRelative_AngleXZ = deathDirection.angleXZ;
	die.directionRelative_AngleY = deathDirection.angleY;
	die.directionRelative_Force = deathDirection.force;
	die.killType = killType;
	die.killerID = source;
	die.lootOwnerID = source;
	die.Send(UNASSIGNED_SYSTEM_ADDRESS);

	// Live stunned every dead enemy right after its Die (7,098 of 7,105 deaths of objects with combat AI): no
	// originator, push, can't attack, move or turn, ignoring immunity. Nothing else that dies gets it.
	if (m_Parent->HasComponent(eReplicaComponentType::BASE_COMBAT_AI)) {
		GameMessages::SetStunned stun;
		stun.target = m_Parent->GetObjectID();
		stun.StateChangeType = eStateChangeType::PUSH;
		stun.bCantAttack = true;
		stun.bCantMove = true;
		stun.bCantTurn = true;
		stun.Send(UNASSIGNED_SYSTEM_ADDRESS);
	}

	// Live told the killer right after Die, before the loot: EnemiesSmashed for an NPC, SmashablesSmashed for another
	// smashable. Racing counts its own (RacingSmashablesSmashed).
	if (owner && owner != m_Parent) {
		auto* killerCharacter = owner->GetComponent<CharacterComponent>();
		if (killerCharacter && !killerCharacter->GetIsRacing()) {
			if (m_IsNPC) killerCharacter->UpdatePlayerStatistic(EnemiesSmashed);
			else if (m_IsSmashable) killerCharacter->UpdatePlayerStatistic(SmashablesSmashed);
		}
	}

	// The killer hears it smashed the object (the client's Die does the same): a smashable chain climbs
	if (killType == eKillType::VIOLENT && source != LWOOBJID_EMPTY) {
		auto* const killer = Game::entityManager->GetEntity(source);
		if (killer) {
			GameMessages::SmashedObject smashed;
			smashed.target = source;
			smashed.templateID = m_Parent->GetLOT();
			smashed.objectID = m_Parent->GetObjectID();
			killer->HandleMsg(smashed);
		}
	}

	//NANI?!
	if (!isPlayer) {
		if (owner != nullptr) {
			// An active smashable chain's level drops its own loot instead of the object's
			GameMessages::CheckSmashchainOverride chain;
			chain.target = owner->GetObjectID();
			if (owner->HandleMsg(chain)) {
				Loot::DropSmashChainLoot(owner, m_Parent->GetObjectID(), chain.lootMatrixID, chain.rarityTableIndex, chain.currencyIndex, chain.currencyLevel);
			} else {
				Loot::DropLoot(owner, m_Parent->GetObjectID(), GetLootMatrixID(), GetMinCoins(), GetMaxCoins());
			}
		}
	} else {
		//Check if this zone allows coin drops
		if (Game::zoneManager->GetPlayerLoseCoinOnDeath() && !g_Hardcore.mode) {
			auto* const character = m_Parent->GetComponent<CharacterComponent>();
			uint64_t coinsTotal = character ? character->GetCoins() : 0;
			const uint64_t minCoinsToLose = Game::zoneManager->GetWorldConfig().coinsLostOnDeathMin;
			if (coinsTotal >= minCoinsToLose) {
				const uint64_t maxCoinsToLose = Game::zoneManager->GetWorldConfig().coinsLostOnDeathMax;
				const float coinPercentageToLose = Game::zoneManager->GetWorldConfig().coinsLostOnDeathPercent;

				uint64_t coinsToLose = std::max(static_cast<uint64_t>(coinsTotal * coinPercentageToLose), minCoinsToLose);
				coinsToLose = std::min(maxCoinsToLose, coinsToLose);

				coinsTotal -= coinsToLose;

				GameMessages::DropClientLoot lootMsg{};
				lootMsg.target = m_Parent->GetObjectID();
				lootMsg.ownerID = m_Parent->GetObjectID();
				lootMsg.currency = coinsToLose;
				lootMsg.spawnPos = m_Parent->GetPosition();
				lootMsg.sourceID = source;
				lootMsg.item = LOT_NULL;
				GameMessages::DeliverLocally(lootMsg);
				if (character) character->SetCoins(coinsTotal, eLootSourceType::DELETION);
				EconomyLedger::RecordMapEvent(IEconomyLedger::eMapEvent::PLAYER_COIN_DROPS, 0, m_Parent->GetPosition(), static_cast<int64_t>(coinsToLose), m_Parent);
			}
		}

		Entity* zoneControl = Game::entityManager->GetZoneControlEntity();
		GameMessages::PlayerDied playerDied;
		playerDied.player = m_Parent;
		if (zoneControl) zoneControl->HandleMsg(playerDied);

		std::vector<Entity*> scriptedActs = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::SCRIPTED_ACTIVITY);
		for (Entity* scriptEntity : scriptedActs) {
			if (!zoneControl || scriptEntity->GetObjectID() != zoneControl->GetObjectID()) { // Don't want to trigger twice on instance worlds
				scriptEntity->HandleMsg(playerDied);
			}
		}
	}

	m_Parent->Kill(owner, killType);
}

void DestroyableComponent::Die(Entity* const murderer, const eKillType killType) {
	m_Parent->RunDieCallbacks();

	// Smashed: the ground it stood on is walkable again
	PhysicsComponent::RemoveNavmeshObstacle(m_NavmeshObstacle);

	//お前はもう死んでいる

	// Die as a server send naming the killer
	GameMessages::NetGameMsgEvent<GameMessages::Die> die;
	die.msg.target = m_Parent->GetObjectID();
	die.msg.killerID = murderer ? murderer->GetObjectID() : LWOOBJID_EMPTY;
	die.msg.killType = killType;
	die.target = m_Parent->GetObjectID();
	die.sender = murderer;
	m_Parent->HandleMsg(die);

	m_Parent->NotifySpawnerOfDeath();

	if (!m_Parent->IsPlayer()) {
		// Live waited a hard coded 12 seconds for death animations of type 0 before networking destruction!
		constexpr float DelayDeathTime = 12.0f;
		const bool waitForDeathAnimation = !GetIsSmashable() && GetDeathBehavior() == 0 && killType != eKillType::SILENT;
		m_Parent->ScheduleDestroy(waitForDeathAnimation ? DelayDeathTime : 0.0f);
	}

	// The level config's grpNameQBShowBricks (read by the client's destroyable): those spawners show the bricks
	const auto& grpNameQBShowBricks = m_Parent->GetVarAsString(u"grpNameQBShowBricks");
	if (!grpNameQBShowBricks.empty()) {
		for (auto* const spawner : Game::zoneManager->GetSpawnersByName(grpNameQBShowBricks)) if (spawner) spawner->Spawn();
		for (auto* const spawner : Game::zoneManager->GetSpawnersInGroup(grpNameQBShowBricks)) if (spawner) spawner->Spawn();
	}
}

std::optional<std::vector<int32_t>> DestroyableComponent::GetLevelFactions(const Entity& entity) {
	if (!entity.HasVar(u"set_faction")) return std::nullopt;
	// override_faction defaults to true when set_faction is there; false keeps the template's factions
	if (entity.HasVar(u"override_faction") && !entity.GetVar<bool>(u"override_faction")) return std::nullopt;

	// Many values have a trailing space ("6 ")
	std::vector<int32_t> factions;
	for (const auto& semicolonSplit : GeneralUtils::SplitString(entity.GetVarAsString(u"set_faction"), ';')) {
		for (const auto& faction : GeneralUtils::SplitString(semicolonSplit, ' ')) {
			const auto factionToAdd = GeneralUtils::TryParse<int32_t>(faction);
			if (factionToAdd) factions.push_back(factionToAdd.value());
		}
	}
	return factions;
}

std::optional<int32_t> DestroyableComponent::GetLevelLootMatrix(const Entity& entity) {
	if (entity.HasVar(u"smashable_loot_matrix_set") && !entity.GetVar<bool>(u"smashable_loot_matrix_set")) return std::nullopt;
	if (!entity.HasVar(u"smashable_loot_matrix")) return std::nullopt;

	const auto lootMatrix = entity.GetVar<int32_t>(u"smashable_loot_matrix");
	if (lootMatrix == -1) return std::nullopt;
	return lootMatrix;
}

void DestroyableComponent::SetFaction(int32_t factionID, bool ignoreChecks) {
	m_FactionIDs.clear();
	m_EnemyFactionIDs.clear();

	AddFaction(factionID, ignoreChecks);
}

void DestroyableComponent::SetStatusImmunity(
	const eStateChangeType state,
	const bool bImmuneToBasicAttack,
	const bool bImmuneToDamageOverTime,
	const bool bImmuneToKnockback,
	const bool bImmuneToInterrupt,
	const bool bImmuneToSpeed,
	const bool bImmuneToImaginationGain,
	const bool bImmuneToImaginationLoss,
	const bool bImmuneToQuickbuildInterrupt,
	const bool bImmuneToPullToPoint) {

	if (state == eStateChangeType::POP) {
		if (bImmuneToBasicAttack && m_ImmuneToBasicAttackCount > 0) 				m_ImmuneToBasicAttackCount -= 1;
		if (bImmuneToDamageOverTime && m_ImmuneToDamageOverTimeCount > 0) 			m_ImmuneToDamageOverTimeCount -= 1;
		if (bImmuneToKnockback && m_ImmuneToKnockbackCount > 0) 					m_ImmuneToKnockbackCount -= 1;
		if (bImmuneToInterrupt && m_ImmuneToInterruptCount > 0) 					m_ImmuneToInterruptCount -= 1;
		if (bImmuneToSpeed && m_ImmuneToSpeedCount > 0) 							m_ImmuneToSpeedCount -= 1;
		if (bImmuneToImaginationGain && m_ImmuneToImaginationGainCount > 0) 		m_ImmuneToImaginationGainCount -= 1;
		if (bImmuneToImaginationLoss && m_ImmuneToImaginationLossCount > 0) 		m_ImmuneToImaginationLossCount -= 1;
		if (bImmuneToQuickbuildInterrupt && m_ImmuneToQuickbuildInterruptCount > 0) m_ImmuneToQuickbuildInterruptCount -= 1;
		if (bImmuneToPullToPoint && m_ImmuneToPullToPointCount > 0) 				m_ImmuneToPullToPointCount -= 1;

	} else if (state == eStateChangeType::PUSH) {
		if (bImmuneToBasicAttack) 			m_ImmuneToBasicAttackCount += 1;
		if (bImmuneToDamageOverTime) 		m_ImmuneToDamageOverTimeCount += 1;
		if (bImmuneToKnockback) 			m_ImmuneToKnockbackCount += 1;
		if (bImmuneToInterrupt) 			m_ImmuneToInterruptCount += 1;
		if (bImmuneToSpeed) 				m_ImmuneToSpeedCount += 1;
		if (bImmuneToImaginationGain) 		m_ImmuneToImaginationGainCount += 1;
		if (bImmuneToImaginationLoss) 		m_ImmuneToImaginationLossCount += 1;
		if (bImmuneToQuickbuildInterrupt) 	m_ImmuneToQuickbuildInterruptCount += 1;
		if (bImmuneToPullToPoint) 			m_ImmuneToPullToPointCount += 1;
	}

	GameMessages::SetStatusImmunity statusImmunity;
	statusImmunity.target = m_Parent->GetObjectID();
	statusImmunity.StateChangeType = state;
	statusImmunity.bImmuneToBasicAttack = bImmuneToBasicAttack;
	statusImmunity.bImmuneToDOT = bImmuneToDamageOverTime;
	statusImmunity.bImmuneToKnockback = bImmuneToKnockback;
	statusImmunity.bImmuneToInterrupt = bImmuneToInterrupt;
	statusImmunity.bImmuneToSpeed = bImmuneToSpeed;
	statusImmunity.bImmuneToImaginationGain = bImmuneToImaginationGain;
	statusImmunity.bImmuneToImaginationLoss = bImmuneToImaginationLoss;
	statusImmunity.bImmuneToQuickbuildInterrupt = bImmuneToQuickbuildInterrupt;
	statusImmunity.bImmuneToPullToPoint = bImmuneToPullToPoint;
	statusImmunity.Send(m_Parent->GetSystemAddress());
}

void DestroyableComponent::FixStats() {
	auto* entity = GetParent();

	if (entity == nullptr) return;

	// Reset skill component and buff component
	auto* skillComponent = entity->GetComponent<SkillComponent>();
	auto* buffComponent = entity->GetComponent<BuffComponent>();
	auto* missionComponent = entity->GetComponent<MissionComponent>();
	auto* inventoryComponent = entity->GetComponent<InventoryComponent>();
	auto* destroyableComponent = entity->GetComponent<DestroyableComponent>();

	// If any of the components are nullptr, return
	if (skillComponent == nullptr || buffComponent == nullptr || missionComponent == nullptr || inventoryComponent == nullptr || destroyableComponent == nullptr) {
		return;
	}

	// Save the current stats
	int32_t currentHealth = destroyableComponent->GetHealth();
	int32_t currentArmor = destroyableComponent->GetArmor();
	int32_t currentImagination = destroyableComponent->GetImagination();

	// Unequip all items
	const auto equipped = inventoryComponent->GetEquippedItems();

	for (const auto& equippedItem : equipped) {
		// Get the item with the item ID
		auto* item = inventoryComponent->FindItemById(equippedItem.second.id);

		if (item == nullptr) {
			continue;
		}

		// Unequip the item
		item->UnEquip();
	}

	// Base stats
	int32_t maxHealth = 4;
	int32_t maxArmor = 0;
	int32_t maxImagination = 0;

	// Go through all completed missions and add the reward stats
	for (auto& pair : missionComponent->GetMissions()) {
		auto* mission = pair.second;

		if (!mission->IsComplete()) {
			continue;
		}

		// Add the stats
		const auto& info = mission->GetClientInfo();

		maxHealth += info.reward_maxhealth;
		maxImagination += info.reward_maximagination;
	}

	// Set the base stats
	destroyableComponent->SetMaxHealth(maxHealth);
	destroyableComponent->SetMaxArmor(maxArmor);
	destroyableComponent->SetMaxImagination(maxImagination);

	// Re-apply all buffs
	buffComponent->ReApplyBuffs();

	// Requip all items
	for (const auto& equippedItem : equipped) {
		// Get the item with the item ID
		auto* item = inventoryComponent->FindItemById(equippedItem.second.id);

		if (item == nullptr) {
			continue;
		}

		// Equip the item
		item->Equip();
	}

	// Fetch correct max stats after everything is done
	maxHealth = destroyableComponent->GetMaxHealth();
	maxArmor = destroyableComponent->GetMaxArmor();
	maxImagination = destroyableComponent->GetMaxImagination();

	// If any of the current stats are more than their max, set them to the max
	if (currentHealth > maxHealth) currentHealth = maxHealth;
	if (currentArmor > maxArmor) currentArmor = maxArmor;
	if (currentImagination > maxImagination) currentImagination = maxImagination;

	// Restore current stats
	destroyableComponent->SetHealth(currentHealth);
	destroyableComponent->SetArmor(currentArmor);
	destroyableComponent->SetImagination(currentImagination);

	// Serialize the entity
	Game::entityManager->SerializeEntity(entity);
}

void DestroyableComponent::AddOnHitCallback(const std::function<void(Entity*)>& callback) {
	m_OnHitCallbacks.push_back(callback);
}

void DestroyableComponent::ReloadHardcoreConfig() {
	auto hcmode = Game::config->GetValue("hardcore_mode");
	g_Hardcore.mode = hcmode.empty() ? false : (hcmode == "1");
	auto hcUscorePercent = Game::config->GetValue("hardcore_lose_uscore_on_death_percent");
	g_Hardcore.loseUscoreOnDeathPercent = hcUscorePercent.empty() ? 10 : GeneralUtils::TryParse<uint32_t>(hcUscorePercent).value_or(10);
	auto hcUscoreMult = Game::config->GetValue("hardcore_uscore_enemies_multiplier");
	g_Hardcore.uscoreEnemiesMultiplier = hcUscoreMult.empty() ? 2 : GeneralUtils::TryParse<uint32_t>(hcUscoreMult).value_or(2);
	auto hcDropInv = Game::config->GetValue("hardcore_dropinventory_on_death");
	g_Hardcore.dropInventoryOnDeath = hcDropInv.empty() ? false : (hcDropInv == "1");
	ParseDelimSetting<LOT>(g_Hardcore.excludedItemDrops, "hardcore_excluded_item_drops");

	// We don't need to save the worlds, just need to check if this one is in the list
	std::set<LWOMAPID> worlds;
	ParseDelimSetting<LWOMAPID>(worlds, "hardcore_uscore_reduced_worlds");
	g_Hardcore.uscoreReduced = worlds.contains(Game::zoneManager->GetZoneID().GetMapID());

	ParseDelimSetting<LOT>(g_Hardcore.uscoreReducedLots, "hardcore_uscore_reduced_lots");
	ParseDelimSetting<LOT>(g_Hardcore.uscoreExcludedEnemies, "hardcore_uscore_excluded_enemies");
	ParseDelimSetting<LWOMAPID>(g_Hardcore.disabledWorlds, "hardcore_disabled_worlds");

	auto hcXpReduction = Game::config->GetValue("hardcore_uscore_reduction");
	g_Hardcore.uscoreReduction = hcXpReduction.empty() ? 1.0f : GeneralUtils::TryParse<float>(hcXpReduction).value_or(1.0f);
	g_Hardcore.mode = g_Hardcore.disabledWorlds.contains(Game::zoneManager->GetZoneID().GetMapID()) ? false : g_Hardcore.mode;
	auto hcCoinKeep = Game::config->GetValue("hardcore_coin_keep");
	g_Hardcore.coinKeep = hcCoinKeep.empty() ? 0.0f : GeneralUtils::TryParse<float>(hcCoinKeep).value_or(0.0f);
}

void DestroyableComponent::InitializeHardcoreConfig() {
	Game::config->AddConfigHandler([]() { ReloadHardcoreConfig(); });
	ReloadHardcoreConfig();
	// If cloneID is not zero, then hardcore mode is disabled
	// aka minigames and props
	if (Game::zoneManager->GetZoneID().GetCloneID() != 0) g_Hardcore.mode = false;
}

void DestroyableComponent::DoHardcoreModeDrops(const LWOOBJID source) {
	//check if this is a player:
	if (m_Parent->IsPlayer()) {
		//remove hardcore_lose_uscore_on_death_percent from the player's uscore:
		auto* character = m_Parent->GetComponent<CharacterComponent>();
		if (!character) return;

		auto uscore = character->GetUScore();

		auto uscoreToLose = static_cast<uint64_t>(uscore * (g_Hardcore.loseUscoreOnDeathPercent / 100.0f));
		LOG("Player %llu has lost %llu uscore!", m_Parent->GetObjectID(), uscoreToLose);
		character->SetUScore(uscore - uscoreToLose, EconomyLedger::HARDCORE_DEATH_SOURCE);

		GameMessages::ModifyLEGOScore modifyScore;
		modifyScore.target = m_Parent->GetObjectID();
		modifyScore.score = -uscoreToLose;
		modifyScore.sourceType = eLootSourceType::MISSION;
		modifyScore.SendToClient(m_Parent->GetSystemAddress());

		if (g_Hardcore.dropInventoryOnDeath) {
			//drop all items from inventory:
			auto* inventory = m_Parent->GetComponent<InventoryComponent>();
			if (inventory) {
				//get the items inventory:
				auto items = inventory->GetInventory(eInventoryType::ITEMS);
				if (items) {
					auto itemMap = items->GetItems();
					if (!itemMap.empty()) {
						for (const auto item : itemMap | std::views::values) {
							// Don't drop excluded items or null ones
							if (!item || g_Hardcore.excludedItemDrops.contains(item->GetLot())) continue;
							GameMessages::DropClientLoot lootMsg{};
							lootMsg.target = m_Parent->GetObjectID();
							lootMsg.ownerID = m_Parent->GetObjectID();
							lootMsg.sourceID = m_Parent->GetObjectID();
							lootMsg.item = item->GetLot();
							lootMsg.count = 1;
							lootMsg.spawnPos = m_Parent->GetPosition();
							for (int i = 0; i < item->GetCount(); i++) Loot::DropItem(*m_Parent, lootMsg);
							item->SetCount(0, false, false);
						}
						Game::entityManager->SerializeEntity(m_Parent);
					}
				}
			}
		}

		//get character:
		auto* chars = m_Parent->GetComponent<CharacterComponent>();
		if (chars) {
			auto oldCoins = chars->GetCoins();
			// Floor this so there arent coins generated from rounding
			auto coins = static_cast<uint64_t>(oldCoins * g_Hardcore.coinKeep);
			auto coinsToDrop = oldCoins - coins;
			LOG("Player had %llu coins, will lose %i coins to have %i", oldCoins, coinsToDrop, coins);

			//lose all coins:
			chars->SetCoins(coins, eLootSourceType::NONE);
			if (coinsToDrop > 0) EconomyLedger::RecordMapEvent(IEconomyLedger::eMapEvent::PLAYER_COIN_DROPS, 0, m_Parent->GetPosition(), static_cast<int64_t>(coinsToDrop), m_Parent);

			//drop all coins:
			constexpr auto MAX_TO_DROP_PER_GM = 100'000;
			GameMessages::DropClientLoot lootMsg{};
			lootMsg.target = m_Parent->GetObjectID();
			lootMsg.ownerID = m_Parent->GetObjectID();
			lootMsg.spawnPos = m_Parent->GetPosition();
			lootMsg.sourceID = source;
			lootMsg.item = LOT_NULL;
			GameMessages::DeliverLocally(lootMsg);
			lootMsg.Send(m_Parent->GetSystemAddress());
			while (coinsToDrop > MAX_TO_DROP_PER_GM) {
				LOG("Dropping 100,000, %llu left", coinsToDrop);
				lootMsg.currency = 100'000;
				GameMessages::DeliverLocally(lootMsg);
				lootMsg.Send(m_Parent->GetSystemAddress());
				coinsToDrop -= 100'000;
			}
			lootMsg.currency = coinsToDrop;
			GameMessages::DeliverLocally(lootMsg);
			lootMsg.Send(m_Parent->GetSystemAddress());
		}
		return;
	}

	//award the player some u-score:
	auto* player = Game::entityManager->GetEntity(source);
	if (player && player->IsPlayer()) {
		const auto lot = m_Parent->GetLOT();
		auto* playerStats = player->GetComponent<CharacterComponent>();
		if (playerStats && GetMaxHealth() > 0 && !g_Hardcore.uscoreExcludedEnemies.contains(lot)) {
			//get the maximum health from this enemy:
			auto maxHealth = GetMaxHealth();
			const auto uscoreMultiplier = g_Hardcore.uscoreEnemiesMultiplier;
			const bool isUscoreReducedLot =
				g_Hardcore.uscoreReducedLots.contains(lot) ||
				g_Hardcore.uscoreReduced;
			const auto uscoreReduction = isUscoreReducedLot ? g_Hardcore.uscoreReduction : 1.0f;

			int uscore = maxHealth * g_Hardcore.uscoreEnemiesMultiplier * uscoreReduction;
			LOG("Rewarding player %llu with %i uscore for killing enemy %i", player->GetObjectID(), uscore, lot);
			playerStats->SetUScore(playerStats->GetUScore() + uscore, EconomyLedger::HARDCORE_KILL_SOURCE);
			GameMessages::ModifyLEGOScore modifyScore;
			modifyScore.target = player->GetObjectID();
			modifyScore.score = uscore;
			modifyScore.sourceType = eLootSourceType::MISSION;
			modifyScore.SendToClient(player->GetSystemAddress());

			Game::entityManager->SerializeEntity(m_Parent);
		}
	}
}

bool DestroyableComponent::OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	auto& destroyableInfo = reportInfo.info->PushDebug("Destroyable");
	destroyableInfo.PushDebug<AMFIntValue>("DestructibleComponent DB Table Template ID") = m_ComponentID;

	if (m_CurrencyIndex == -1) {
		destroyableInfo.PushDebug<AMFBoolValue>("Has Loot Currency") = false;
	} else {
		destroyableInfo.PushDebug<AMFIntValue>("Loot Currency ID") = m_CurrencyIndex;
		auto& detailedCoinInfo = destroyableInfo.PushDebug("Coin Info");
		detailedCoinInfo.PushDebug<AMFIntValue>("Min Coins") = m_MinCoins;
		detailedCoinInfo.PushDebug<AMFIntValue>("Max Coins") = m_MaxCoins;
	}

	if (m_LootMatrixID == -1 || m_LootMatrixID == 0) {
		destroyableInfo.PushDebug<AMFBoolValue>("Has Loot Matrix") = false;
	} else {
		auto& lootInfo = destroyableInfo.PushDebug("Loot Info");
		lootInfo.PushDebug<AMFIntValue>("Loot Matrix ID") = m_LootMatrixID;
		auto* const componentsRegistryTable = CDClientManager::GetTable<CDComponentsRegistryTable>();
		auto* const itemComponentTable = CDClientManager::GetTable<CDItemComponentTable>();
		auto* const lootMatrixTable = CDClientManager::GetTable<CDLootMatrixTable>();
		auto* const lootTableTable = CDClientManager::GetTable<CDLootTableTable>();
		auto* const rarityTableTable = CDClientManager::GetTable<CDRarityTableTable>();

		const auto& matrix = lootMatrixTable->GetMatrix(m_LootMatrixID);

		for (const auto& entry : matrix) {
			auto& thisEntry = lootInfo.PushDebug("Loot table Index - " + std::to_string(entry.LootTableIndex));
			thisEntry.PushDebug<AMFDoubleValue>("Percent chance to drop") = entry.percent * 100.0f;
			thisEntry.PushDebug<AMFDoubleValue>("Minimum amount to drop") = entry.minToDrop;
			thisEntry.PushDebug<AMFDoubleValue>("Maximum amount to drop") = entry.maxToDrop;
			const auto& lootTable = lootTableTable->GetTable(entry.LootTableIndex);
			const auto& rarityTable = rarityTableTable->GetRarityTable(entry.RarityTableIndex);

			auto& thisRarity = thisEntry.PushDebug("Rarity");
			for (const auto& rarity : rarityTable) {
				thisRarity.PushDebug<AMFDoubleValue>("Rarity " + std::to_string(rarity.rarity)) = rarity.randmax;
			}

			auto& thisItems = thisEntry.PushDebug("Drop(s) Info");
			for (const auto& loot : lootTable) {
				uint32_t itemComponentId = componentsRegistryTable->GetByIDAndType(loot.itemid, eReplicaComponentType::ITEM);
				uint32_t rarity = itemComponentTable->GetItemComponentByID(itemComponentId).rarity;
				auto title = "%[Objects_" + std::to_string(loot.itemid) + "_name] " + std::to_string(loot.itemid);
				if (loot.MissionDrop) title += " - Mission Drop";
				thisItems.PushDebug(title);
			}
		}
	}

	auto* const entity = Game::entityManager->GetEntity(reportInfo.clientID);
	destroyableInfo.PushDebug<AMFBoolValue>("Is on your team") = entity ? IsFriend(entity) : false;
	auto& stats = destroyableInfo.PushDebug("Statistics");
	stats.PushDebug<AMFIntValue>("Health") = m_iHealth;
	stats.PushDebug<AMFDoubleValue>("Maximum Health") = m_fMaxHealth;
	stats.PushDebug<AMFIntValue>("Armor") = m_iArmor;
	stats.PushDebug<AMFDoubleValue>("Maximum Armor") = m_fMaxArmor;
	stats.PushDebug<AMFIntValue>("Imagination") = m_iImagination;
	stats.PushDebug<AMFDoubleValue>("Maximum Imagination") = m_fMaxImagination;
	stats.PushDebug<AMFIntValue>("Damage Absorption Points") = m_DamageToAbsorb;
	stats.PushDebug<AMFBoolValue>("Is GM Immune") = m_IsGMImmune;
	stats.PushDebug<AMFBoolValue>("Is Shielded") = m_IsShielded;
	destroyableInfo.PushDebug<AMFIntValue>("Attacks To Block") = m_AttacksToBlock;
	destroyableInfo.PushDebug<AMFIntValue>("Damage Reduction") = m_DamageReduction;
	std::stringstream factionsStream;
	for (const auto factionID : m_FactionIDs) {
		factionsStream << factionID << " ";
	}

	destroyableInfo.PushDebug<AMFStringValue>("Factions") = factionsStream.str();

	factionsStream.str("");
	for (const auto enemyFactionID : m_EnemyFactionIDs) {
		factionsStream << enemyFactionID << " ";
	}

	destroyableInfo.PushDebug<AMFStringValue>("Enemy Factions") = factionsStream.str();

	destroyableInfo.PushDebug<AMFBoolValue>("Is A Smashable") = m_IsSmashable;
	destroyableInfo.PushDebug<AMFBoolValue>("Is Smashed") = m_IsSmashed;
	destroyableInfo.PushDebug<AMFBoolValue>("Is Module Assembly") = m_IsModuleAssembly;
	destroyableInfo.PushDebug<AMFDoubleValue>("Explode Factor") = m_ExplodeFactor;
	destroyableInfo.PushDebug<AMFBoolValue>("Has Threats") = m_HasThreats;

	destroyableInfo.PushDebug<AMFStringValue>("Killer ID", "LWOOBJID") = std::to_string(m_KillerID);

	// "Scripts"; idk what to do about scripts yet
	auto& immuneCounts = destroyableInfo.PushDebug("Immune Counts");
	immuneCounts.PushDebug<AMFIntValue>("Basic Attack") = m_ImmuneToBasicAttackCount;
	immuneCounts.PushDebug<AMFIntValue>("Damage Over Time") = m_ImmuneToDamageOverTimeCount;
	immuneCounts.PushDebug<AMFIntValue>("Knockback") = m_ImmuneToKnockbackCount;
	immuneCounts.PushDebug<AMFIntValue>("Interrupt") = m_ImmuneToInterruptCount;
	immuneCounts.PushDebug<AMFIntValue>("Speed") = m_ImmuneToSpeedCount;
	immuneCounts.PushDebug<AMFIntValue>("Imagination Gain") = m_ImmuneToImaginationGainCount;
	immuneCounts.PushDebug<AMFIntValue>("Imagination Loss") = m_ImmuneToImaginationLossCount;
	immuneCounts.PushDebug<AMFIntValue>("Quickbuild Interrupt") = m_ImmuneToQuickbuildInterruptCount;
	immuneCounts.PushDebug<AMFIntValue>("Pull To Point") = m_ImmuneToPullToPointCount;

	auto& deathInfo = destroyableInfo.PushDebug("Death Info");
	deathInfo.PushDebug<AMFBoolValue>("Is Dead") = m_IsDead;
	switch (m_DeathBehavior) {
	case 0:
		deathInfo.PushDebug<AMFStringValue>("Death Behavior") = "Fade";
		break;
	case 1:
		deathInfo.PushDebug<AMFStringValue>("Death Behavior") = "Stay";
		break;
	case 2:
		deathInfo.PushDebug<AMFStringValue>("Death Behavior") = "Immediate";
		break;
	case -1:
		deathInfo.PushDebug<AMFStringValue>("Death Behavior") = "Invulnerable";
		break;
	default:
		deathInfo.PushDebug<AMFStringValue>("Death Behavior") = "Other";
		break;
	}
	destroyableInfo.PushDebug<AMFDoubleValue>("Damage Cooldown Timer") = m_DamageCooldownTimer;

	return true;
}

bool DestroyableComponent::OnSetFaction(GameMessages::SetFaction& setFaction) {
	m_DirtyHealth = true;
	Game::entityManager->SerializeEntity(m_Parent);
	SetFaction(setFaction.factionID, setFaction.bIgnoreChecks);
	return true;
}

bool DestroyableComponent::MsgGetEnemyLootTag(GameMessages::GetEnemyLootTag& msg) {
	msg.enemyID = m_LootTagOwner;
	return true;
}

bool DestroyableComponent::OnIsDead(GameMessages::IsDead& isDead) {
	isDead.bDead = m_IsDead || (GetHealth() == 0 && GetArmor() == 0);
	return true;
}

bool DestroyableComponent::MsgBelongsToFaction(GameMessages::BelongsToFaction& msg) {
	msg.bIsInFaction = HasFaction(msg.factionID);
	return true;
}

bool DestroyableComponent::MsgSetHealth(GameMessages::SetHealth& msg) {
	SetHealth(msg.health);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool DestroyableComponent::MsgGetHealth(GameMessages::GetHealth& msg) {
	msg.health = GetHealth();
	return true;
}

bool DestroyableComponent::MsgSetMaxHealth(GameMessages::SetMaxHealth& msg) {
	SetMaxHealth(msg.health);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool DestroyableComponent::MsgGetMaxHealth(GameMessages::GetMaxHealth& msg) {
	msg.health = GetMaxHealth();
	return true;
}

void DestroyableComponent::Resurrect() {
	Entity* const entity = m_Parent;
	// Restore the players health after the animation for respawning has finished.
	// This is when the health appered back in live, not immediately upon requesting respawn
	// Add a half second in case someone decides to cheat and move during the death animation
	// and just make sure the client has time to be ready.
	constexpr float respawnTime = 3.66700005531311f + 0.5f;
	m_IsResurrecting = true;
	entity->AddCallbackTimer(respawnTime, [=]() {
		GameMessages::PlayerResurrectionFinished msg;
		entity->NotifyPlayerResurrectionFinished(msg);
		auto* destroyableComponent = entity->GetComponent<DestroyableComponent>();
		if (destroyableComponent) destroyableComponent->m_IsResurrecting = false;

		if (destroyableComponent != nullptr && entity->GetLOT() == 1) {
			destroyableComponent->SetIsDead(false);
			auto* levelComponent = entity->GetComponent<LevelProgressionComponent>();
			if (levelComponent) {
				int32_t healthToRestore = levelComponent->GetLevel() >= 45 ? 8 : 4;
				if (healthToRestore > destroyableComponent->GetMaxHealth()) healthToRestore = destroyableComponent->GetMaxHealth();
				destroyableComponent->SetHealth(healthToRestore);

				int32_t imaginationToRestore = levelComponent->GetLevel() >= 45 ? 20 : 6;
				if (imaginationToRestore > destroyableComponent->GetMaxImagination()) imaginationToRestore = destroyableComponent->GetMaxImagination();
				destroyableComponent->SetImagination(imaginationToRestore);
			}
		}
		});

	GameMessages::Resurrect resurrect;
	resurrect.target = entity->GetObjectID();
	resurrect.bRezImmediately = false;
	resurrect.Send(UNASSIGNED_SYSTEM_ADDRESS);

	if (auto* const petControl = entity->GetComponent<PetControlComponent>()) petControl->OnOwnerResurrected();
}

void DestroyableComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	/**
	 * The destroyable component. The client makes one (with a status effect and a buff component in front of it) for
	 * a DESTROYABLE registry entry, whose id is the DestructibleComponent row. Collectibles and smashable (is_smashable)
	 * objects without that entry get one too, with no row.
	 */
	const auto destroyableComponentID = state.GetComponentID(eReplicaComponentType::DESTROYABLE);
	if (destroyableComponentID > 0) {
		entity.AddComponent<StatusEffectComponent>(-1);
		entity.AddComponent<BuffComponent>(destroyableComponentID);
	}

	// A collectible's (right after it) and a smashable object's (after the walk) come later, as the client makes them
	if (destroyableComponentID > 0) {
		// The row, the level config and a character's save, in the client's order
		entity.AddComponent<DestroyableComponent>(destroyableComponentID);
	}
}

bool DestroyableComponent::MsgRequestDie(GameMessages::NetGameMsgEvent<GameMessages::RequestDie>& event) {
	// A player asks for their own death or that of the vehicle they drive
	if (event.IsFromClient() && !CheatDetection::IsSendersPlayer(m_Parent->GetObjectID(), event.sysAddr)) {
		LOG("Object %llu (LOT %i) is not the player that asked for its death or their vehicle", m_Parent->GetObjectID(), m_Parent->GetLOT());
		return false;
	}

	const auto& request = event.msg;
	Entity* entity = m_Parent;
	auto* const zoneController = Game::zoneManager->GetZoneControlObject();
	auto* const racingControlComponent = RacingControlComponent::Of(zoneController);

	LOG("Got die request: %i", entity->GetLOT());

	if (racingControlComponent != nullptr) {
		auto* const possessableComponent = entity->GetComponent<PossessableComponent>();

		if (possessableComponent != nullptr) {
			entity = Game::entityManager->GetEntity(possessableComponent->GetPossessor());

			if (entity == nullptr) return true;
		}

		racingControlComponent->OnRequestDie(entity);
	} else {
		Smash(request.killerID, request.killType, request.deathType);
	}
	return true;
}

bool DestroyableComponent::MsgRequestSmashPlayer(GameMessages::NetGameMsgEvent<GameMessages::RequestSmashPlayer>& event) {
	// A player asks for their own smash
	if (event.IsFromClient() && !event.SenderIsTarget(m_Parent)) {
		LOG("Object %llu (LOT %i) is not the player that asked for its smash", m_Parent->GetObjectID(), m_Parent->GetLOT());
		return false;
	}
	m_Parent->Smash(m_Parent->GetObjectID());
	return true;
}

// LWODestroyableComponent::SendMessage: only an object that is dead and not already resurrecting is
// resurrected (live: all 17 requests in the captures came after the player's Die and before its Resurrect)
bool DestroyableComponent::MsgRequestResurrect(GameMessages::NetGameMsgEvent<GameMessages::RequestResurrect>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	if (!GetIsDead() || GetIsResurrecting()) return true;
	Resurrect();
	return true;
}

bool DestroyableComponent::MsgResurrect(GameMessages::NetGameMsgEvent<GameMessages::Resurrect>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	Entity* const zoneControl = Game::entityManager->GetZoneControlEntity();
	if (zoneControl) {
		zoneControl->GetScript()->OnPlayerResurrected(zoneControl, m_Parent);
	}

	const auto scriptedActs = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::SCRIPTED_ACTIVITY);
	for (Entity* const scriptEntity : scriptedActs) {
		if (!zoneControl || scriptEntity->GetObjectID() != zoneControl->GetObjectID()) { // Don't want to trigger twice on instance worlds
			scriptEntity->GetScript()->OnPlayerResurrected(scriptEntity, m_Parent);
		}
	}
	return true;
}

bool DestroyableComponent::MsgDropClientLoot(GameMessages::NetGameMsgEvent<GameMessages::DropClientLoot>& event) {
	const auto& dropLootMsg = event.msg;
	if (dropLootMsg.item != LOT_NULL && dropLootMsg.item != 0) {
		const auto* const source = Game::entityManager->GetEntity(dropLootMsg.sourceID);
		Loot::Info info{
			.id = dropLootMsg.lootID,
			.lot = dropLootMsg.item,
			.count = dropLootMsg.count,
			.sourceLot = source ? source->GetLOT() : 0,
		};
		if (auto* const inventory = m_Parent->GetComponent<InventoryComponent>()) inventory->AddDroppedLoot(info);
	}

	if (dropLootMsg.item == LOT_NULL && dropLootMsg.currency != 0) {
		if (auto* const characterComponent = m_Parent->GetComponent<CharacterComponent>()) characterComponent->RegisterCoinDrop(dropLootMsg.currency);
	}

	return true;
}

bool DestroyableComponent::MsgSetImmunity(GameMessages::SetImmunity& msg) {
	SetIsImmune(msg.immunity);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool DestroyableComponent::MsgIsEnemy(GameMessages::IsEnemy& msg) {
	const auto* const target = Game::entityManager->GetEntity(msg.targetID);
	msg.enemy = target && target->GetComponent<DestroyableComponent>() && IsEnemy(target);
	return true;
}

bool DestroyableComponent::MsgSetImagination(GameMessages::SetImagination& msg) {
	SetImagination(msg.imagination);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool DestroyableComponent::MsgSetArmor(GameMessages::SetArmor& msg) {
	SetArmor(msg.armor);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool DestroyableComponent::MsgGetMaxArmor(GameMessages::GetMaxArmor& msg) {
	msg.armor = GetMaxArmor();
	return true;
}

bool DestroyableComponent::MsgGetFaction(GameMessages::GetFaction& msg) {
	msg.faction = m_FactionIDs.empty() ? 0 : m_FactionIDs.front();
	msg.factionList = m_FactionIDs;
	return true;
}

bool DestroyableComponent::MsgGetCurrentLootMatrix(GameMessages::GetCurrentLootMatrix& msg) {
	msg.iMatrix = static_cast<int32_t>(GetLootMatrixID());
	return true;
}

bool DestroyableComponent::MsgModifyFaction(GameMessages::ModifyFaction& msg) {
	if (!msg.bAddFaction) return false;
	AddFaction(msg.factionID);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool DestroyableComponent::MsgGetArmor(GameMessages::GetArmor& msg) {
	msg.armor = static_cast<int32_t>(GetArmor());
	return true;
}

bool DestroyableComponent::MsgGetImagination(GameMessages::GetImagination& msg) {
	msg.imagination = GetImagination();
	return true;
}

bool DestroyableComponent::MsgGetMaxImagination(GameMessages::GetMaxImagination& msg) {
	msg.imagination = static_cast<int32_t>(GetMaxImagination());
	return true;
}

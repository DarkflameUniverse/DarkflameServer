#include "LevelProgressionComponent.h"
#include "MissionMessages.h"
#include "ControllablePhysicsComponent.h"
#include "InventoryComponent.h"
#include "FlagComponent.h"
#include "MissionComponent.h"
#include "PetControlComponent.h"
#include "StringifiedEnum.h"
#include "CharacterComponent.h"
#include "tinyxml2.h"
#include "CDClientManager.h"
#include "CDLevelProgressionLookupTable.h"
#include "EffectsMessages.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "ZoneMessages.h"
#include "dConfig.h"

#include <sstream>

#include "CDRewardsTable.h"

LevelProgressionComponent::LevelProgressionComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	m_Parent = parent;
	m_Level = 1;
	m_SpeedBase = 500.0f;
	m_CharacterVersion = eCharacterVersion::LIVE;

	RegisterMsg(&LevelProgressionComponent::MsgNotifyServerLevelProcessingComplete);
}

void LevelProgressionComponent::WriteSaveData(tinyxml2::XMLDocument& doc) {
	tinyxml2::XMLElement* level = doc.FirstChildElement("obj")->FirstChildElement("lvl");
	if (!level) {
		LOG("Failed to find lvl tag while updating XML!");
		return;
	}
	level->SetAttribute("l", m_Level);
	level->SetAttribute("sb", m_SpeedBase);
	level->SetAttribute("cv", static_cast<uint32_t>(m_CharacterVersion));
}

void LevelProgressionComponent::LoadFromSaveData(const tinyxml2::XMLDocument& doc) {
	auto* level = doc.FirstChildElement("obj")->FirstChildElement("lvl");
	if (!level) {
		LOG("Failed to find lvl tag while loading XML!");
		return;
	}
	level->QueryAttribute("l", &m_Level);
	level->QueryAttribute("sb", &m_SpeedBase);
	// A save from before character versions has no cv: keep the version the component starts with
	auto characterVersion = static_cast<uint32_t>(m_CharacterVersion);
	level->QueryAttribute("cv", &characterVersion);
	m_CharacterVersion = static_cast<eCharacterVersion>(characterVersion);
}

void LevelProgressionComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	outBitStream.Write(bIsInitialUpdate || m_DirtyLevelInfo);
	if (bIsInitialUpdate || m_DirtyLevelInfo) outBitStream.Write(m_Level);
	// A construction goes to one client; the players already watching still need a waiting change
	if (!bIsInitialUpdate) m_DirtyLevelInfo = false;
}

void LevelProgressionComponent::HandleLevelUp() {
	auto* rewardsTable = CDClientManager::GetTable<CDRewardsTable>();

	const auto& rewards = rewardsTable->GetByLevelID(m_Level);
	bool rewardingItem = rewards.size() > 0;

	auto* inventoryComponent = m_Parent->GetComponent<InventoryComponent>();
	auto* controllablePhysicsComponent = m_Parent->GetComponent<ControllablePhysicsComponent>();

	if (!inventoryComponent || !controllablePhysicsComponent) return;
	GameMessages::NotifyLevelRewards levelRewards;
	levelRewards.target = m_Parent->GetObjectID();
	levelRewards.level = m_Level;

	// Tell the client we beginning to send level rewards.
	levelRewards.sendingRewards = rewardingItem;
	if (rewardingItem) levelRewards.SendToClient(m_Parent->GetSystemAddress());

	for (const auto& reward : rewards) {
		switch (reward.rewardType) {
		case 0:
			inventoryComponent->AddItem(reward.value, reward.count, eLootSourceType::LEVEL_REWARD);
			break;
		case 4:
		{
			auto* items = inventoryComponent->GetInventory(eInventoryType::ITEMS);
			items->SetSize(items->GetSize() + reward.value);
		}
		break;
		case 9:
			SetSpeedBase(static_cast<float>(reward.value) );
			controllablePhysicsComponent->SetSpeedMultiplier(GetSpeedBase() / 500.0f);
			break;
		case 11:
		case 12:
			break;
		default:
			break;
		}
	}
	// Tell the client we have finished sending level rewards.
	levelRewards.sendingRewards = !rewardingItem;
	if (rewardingItem) levelRewards.SendToClient(m_Parent->GetSystemAddress());
}

void LevelProgressionComponent::SetRetroactiveBaseSpeed(){
	if (m_Level >= 20) m_SpeedBase = 525.0f;
	auto* controllablePhysicsComponent = m_Parent->GetComponent<ControllablePhysicsComponent>();
	if (controllablePhysicsComponent) controllablePhysicsComponent->SetSpeedMultiplier(m_SpeedBase / 500.0f);
}

void LevelProgressionComponent::MigrateCharacter() {
	auto* const inventoryComponent = m_Parent->GetComponent<InventoryComponent>();
	auto* const missionComponent = m_Parent->GetComponent<MissionComponent>();
	if (!inventoryComponent || !missionComponent) return;

	// Each step fixes the data of the component that owns it; this keeps their order and the version
	auto version = GetCharacterVersion();
	LOG("Updating character from version %s", StringifiedEnum::ToString(version).data());
	if (version < eCharacterVersion::UP_TO_DATE) {
		switch (version) {
		case eCharacterVersion::RELEASE:
			// TODO: Implement, super low priority
			[[fallthrough]];
		case eCharacterVersion::LIVE:
			LOG("Updating Character Flags");
			if (auto* const flags = m_Parent->GetComponent<FlagComponent>()) flags->SetRetroactiveFlags();
			SetCharacterVersion(eCharacterVersion::PLAYER_FACTION_FLAGS);
			[[fallthrough]];
		case eCharacterVersion::PLAYER_FACTION_FLAGS:
			LOG("Updating Vault Size");
			inventoryComponent->RetroactiveVaultSize();
			SetCharacterVersion(eCharacterVersion::VAULT_SIZE);
			[[fallthrough]];
		case eCharacterVersion::VAULT_SIZE:
			LOG("Updaing Speedbase");
			SetRetroactiveBaseSpeed();
			SetCharacterVersion(eCharacterVersion::SPEED_BASE);
			[[fallthrough]];
		case eCharacterVersion::SPEED_BASE:
			LOG("Removing lots from NJ Jay missions bugged at foss");
			missionComponent->RemoveBuggedJayItems(*inventoryComponent);
			SetCharacterVersion(eCharacterVersion::NJ_JAYMISSIONS);
			[[fallthrough]];
		case eCharacterVersion::NJ_JAYMISSIONS:
			LOG("Fixing Nexus Force Explorer missions");
			missionComponent->FixNexusForceExplorer();
			SetCharacterVersion(eCharacterVersion::NEXUS_FORCE_EXPLORER);
			[[fallthrough]];
		case eCharacterVersion::NEXUS_FORCE_EXPLORER:
			LOG("Fixing pet IDs");
			if (auto* const petControl = m_Parent->GetComponent<PetControlComponent>()) petControl->FixPetIds(*inventoryComponent);
			SetCharacterVersion(eCharacterVersion::PET_IDS);
			[[fallthrough]];
		case eCharacterVersion::PET_IDS:
			LOG("Regenerating item ids");
			inventoryComponent->RegenerateItemIDs();
			SetCharacterVersion(eCharacterVersion::INVENTORY_PERSISTENT_IDS);
			[[fallthrough]];
		case eCharacterVersion::INVENTORY_PERSISTENT_IDS:
			LOG("Fixing racing meta missions");
			missionComponent->FixRacingMetaMissions();
			SetCharacterVersion(eCharacterVersion::UP_TO_DATE);
			[[fallthrough]];
		case eCharacterVersion::UP_TO_DATE:
			break;
		}
	}
}

bool LevelProgressionComponent::MsgNotifyServerLevelProcessingComplete(GameMessages::NetGameMsgEvent<GameMessages::NotifyServerLevelProcessingComplete>& event) {
	// A player levels themselves up
	auto& entity = *m_Parent;
	if (!entity.IsPlayer() || !event.SenderIsTarget(m_Parent)) return false;

	auto* character = entity.GetComponent<CharacterComponent>();
	if (!character) return false;

	// The next level has to exist and the player needs the score for it
	const uint32_t nextLevel = GetLevel() + 1;
	const auto nextLevelEntries = CDClientManager::GetTable<CDLevelProgressionLookupTable>()->Query([nextLevel](const CDLevelProgressionLookup& entry) {
		return entry.id == nextLevel;
		});

	if (nextLevelEntries.empty() || character->GetUScore() < static_cast<int64_t>(nextLevelEntries.front().requiredUScore)) {
		LOG("Player %llu asked for level %u with a score of %lld, which is not enough for it", entity.GetObjectID(), nextLevel, character->GetUScore());
		return true;
	}

	//Update our character's level in memory:
	SetLevel(GetLevel() + 1);

	HandleLevelUp();

	auto* inventoryComponent = entity.GetComponent<InventoryComponent>();

	if (inventoryComponent != nullptr) {
		auto* inventory = inventoryComponent->GetInventory(ITEMS);

		if (inventory != nullptr && Game::config->GetValue("disable_extra_backpack") != "1") {
			inventory->SetSize(inventory->GetSize() + 2);
		}
	}

	//Play the level up effect:
	GameMessages::PlayFXEffect(entity.GetObjectID(), 7074, u"create", "7074").Send(UNASSIGNED_SYSTEM_ADDRESS);

	//Send a notification in chat:
	std::stringstream wss;
	wss << "level=1:";
	wss << GetLevel();
	wss << "\n";
	wss << "name=0:";
	wss << character->GetName();

	// FIXME: only really need utf8 conversion for the name, so move that up?
	std::u16string attrs = GeneralUtils::UTF8ToUTF16(wss.str());
	std::u16string wsText = u"UI_LEVEL_PROGRESSION_LEVELUP_MESSAGE";

	GameMessages::BroadcastTextToChatbox chatboxText;
	chatboxText.target = entity.GetObjectID();
	chatboxText.attrs = attrs;
	chatboxText.wsText = wsText;
	chatboxText.Send(UNASSIGNED_SYSTEM_ADDRESS);
	return true;
}

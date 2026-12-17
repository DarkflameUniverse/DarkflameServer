#include <limits>
#include "ScriptComponent.h"
#include "PropertyEditorComponent.h"
#include "FlagComponent.h"
#include "CharacterComponent.h"
#include "WorldPackets.h"
#include "BitStream.h"
#include "tinyxml2.h"
#include "Game.h"
#include "dConfig.h"
#include "Logger.h"
#include "GeneralUtils.h"
#include "dServer.h"
#include "dZoneManager.h"
#include "CDClientManager.h"
#include "InventoryComponent.h"
#include "DonationVendorComponent.h"
#include "VendorMessages.h"
#include "eInventoryType.h"
#include "Item.h"
#include "ControllablePhysicsComponent.h"
#include "EntityManager.h"
#include "ScriptMessages.h"
#include "HavokVehiclePhysicsComponent.h"
#include "GameMessages.h"
#include "CombatMessages.h"
#include "EffectsMessages.h"
#include "PlayerMessages.h"
#include "BuildingMessages.h"
#include "Item.h"
#include "Amf3.h"
#include "eGameMasterLevel.h"
#include "eGameActivity.h"
#include "User.h"
#include "EconomyLedger.h"
#include "Database.h"
#include "CDRewardCodesTable.h"
#include "CDObjectsTable.h"
#include "CDObjectSkillsTable.h"
#include "CDSkillBehaviorTable.h"
#include "CDBehaviorParameterTable.h"
#include "Behavior.h"

#include <set>
#include <unordered_map>
#include "Mail.h"
#include "ZoneInstanceManager.h"
#include "ClientPackets.h"
#include "MessageType/Game.h"
#include "PlayerMessages.h"
#include <ctime>
#include <utility>
#include <algorithm>
#include <cmath>
#include <ranges>
#include "Entity.h"
#include "ObjectLoadState.h"
#include "LevelProgressionComponent.h"
#include "MountControlComponent.h"
#include "PetCreatorComponent.h"
#include "ActivityMessages.h"
#include "ObjectMessages.h"
#include "HeadspacePicker.h"
#include "LeaderboardManager.h"
#include "ScriptedActivityComponent.h"
#include "MissionComponent.h"
#include "eMissionTaskType.h"
#include "BBBComponent.h"
#include "CppScripts.h"
#include "DestroyableComponent.h"
#include "GhostComponent.h"
#include "InventoryMessages.h"
#include "MiniGameControlComponent.h"
#include "PropertyManagementComponent.h"
#include "RacingControlComponent.h"
#include "TeamsComponent.h"
#include "WorldMigration.h"
#include "ZoneMessages.h"
#include "ePlayerFlag.h"
#include "eReplicaComponentType.h"
#include "DashboardNotify.h"
#include "IBugReports.h"
#include "PlayerManager.h"
#include "PlayerReports.h"
#include "PropertyMessages.h"
#include "HotPropertySlots.h"
#include "NewsHotProperties.h"
#include "RacingMessages.h"
#include "SlashCommandHandler.h"
#include "PlayerForcedMovementComponent.h"
#include "PossessorComponent.h"

CharacterComponent::CharacterComponent(Entity* parent, const int32_t componentID, Character* character, const SystemAddress& systemAddress) : Component(parent, componentID) {
	m_Character = character;

	m_IsRacing = false;
	m_IsGM = false;
	m_IsLanding = false;
	m_IsLEGOClubMember = true;

	m_DirtyCurrentActivity = false;
	m_DirtyGMInfo = false;
	m_DirtySocialInfo = false;

	m_PvpEnabled = false;
	m_GMLevel = character->GetGMLevel();

	RefreshEditorLevel();
	m_Reputation = 0;

	m_CurrentActivity = eGameActivity::NONE;
	m_CountryCode = 0;
	m_LastUpdateTimestamp = std::time(nullptr);
	m_SystemAddress = systemAddress;

	RegisterMsg(&CharacterComponent::OnGetObjectReportInfo);
	RegisterMsg(&CharacterComponent::MsgPickupCurrency);
	RegisterMsg(&CharacterComponent::MsgGetCurrency);
	RegisterMsg(&CharacterComponent::MsgTransferToLastNonInstance);
	RegisterMsg(&CharacterComponent::MsgSetTooltipFlag);
	RegisterMsg(&CharacterComponent::MsgSetLastCustomBuild);
	RegisterMsg(&CharacterComponent::MsgModifyPlayerZoneStatistic);
	RegisterMsg(&CharacterComponent::MsgUpdatePlayerStatistic);
	RegisterMsg(&CharacterComponent::MsgCelebrationCompleted);
	RegisterMsg(&CharacterComponent::MsgSendActivitySummaryLeaderboardData);
	RegisterMsg(&CharacterComponent::MsgParseChatMessage);
	RegisterMsg(&CharacterComponent::MsgReportBug);
	RegisterMsg(&CharacterComponent::MsgGetHotPropertyData);
	RegisterMsg(&CharacterComponent::MsgVerifyAck);
	RegisterMsg(&CharacterComponent::MsgModularAssemblyNIFCompleted);
	RegisterMsg(&CharacterComponent::MsgBuildExitConfirmation);
	RegisterMsg(&CharacterComponent::MsgConfirmDonationOnPlayer);
	RegisterMsg(&CharacterComponent::MsgCancelDonationOnPlayer);
	RegisterMsg(&CharacterComponent::MsgPlayerLoaded);
	RegisterMsg(&CharacterComponent::MsgDie);
	RegisterMsg(&CharacterComponent::MsgRequestUse);
	RegisterMsg(&CharacterComponent::MsgMatchRequest);
	RegisterMsg(&CharacterComponent::MsgRequestActivitySummaryLeaderboardData);
	RegisterMsg(&CharacterComponent::MsgActivityStateChangeRequest);
	RegisterMsg(&CharacterComponent::MsgCinematicUpdate);
	RegisterMsg(&CharacterComponent::MsgGetFactionTokenType);
	RegisterMsg(&CharacterComponent::MsgSmashedObject);
	RegisterMsg(&CharacterComponent::MsgCheckSmashchainOverride);
	RegisterMsg(&CharacterComponent::MsgMessageBoxRespond);
}

bool CharacterComponent::OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {

	auto& cmptType = reportInfo.info->PushDebug("Character");

	cmptType.PushDebug<AMFIntValue>("Component ID") = GeneralUtils::ToUnderlying(ComponentType);
	cmptType.PushDebug<AMFIntValue>("Character's account ID") = m_Character->GetParentUser()->GetAccountID();
	cmptType.PushDebug<AMFBoolValue>("Last log out time") = m_Character->GetLastLogin();
	cmptType.PushDebug<AMFDoubleValue>("Seconds played this session") = m_SessionTimePlayed;
	cmptType.PushDebug<AMFBoolValue>("Editor enabled") = false;
	cmptType.PushDebug<AMFDoubleValue>("Total number of seconds played") = m_TotalTimePlayed;
	cmptType.PushDebug<AMFStringValue>("Total currency") = std::to_string(m_Coins);
	cmptType.PushDebug<AMFStringValue>("Currency able to be picked up") = std::to_string(m_DroppedCoins);
	cmptType.PushDebug<AMFStringValue>("Tooltip flags value") = "0";
	auto& vl = cmptType.PushDebug("Visited Levels");
	for (const auto zoneID : m_VisitedLevels) {
		std::stringstream sstream;
		sstream << "MapID: " << zoneID.GetMapID() << " CloneID: " << zoneID.GetCloneID();
		vl.PushDebug(sstream.str());
	}

	// visited locations
	cmptType.PushDebug<AMFBoolValue>("is a GM") = m_GMLevel > eGameMasterLevel::CIVILIAN;
	cmptType.PushDebug<AMFBoolValue>("Has PVP flag turned on") = m_PvpEnabled;
	cmptType.PushDebug<AMFIntValue>("GM Level") = GeneralUtils::ToUnderlying(m_GMLevel);
	cmptType.PushDebug<AMFIntValue>("Editor level") = GeneralUtils::ToUnderlying(m_EditorLevel);
	cmptType.PushDebug<AMFStringValue>("Guild ID") = std::to_string(m_GuildID);
	cmptType.PushDebug<AMFStringValue>("Guild Name") = GeneralUtils::UTF16ToWTF8(m_GuildName);
	cmptType.PushDebug<AMFDoubleValue>("Reputation") = m_Reputation;
	cmptType.PushDebug<AMFIntValue>("Current Activity Type") = GeneralUtils::ToUnderlying(m_CurrentActivity);
	cmptType.PushDebug<AMFDoubleValue>("Property Clone ID") = m_Character->GetPropertyCloneID();

	return true;
}

CharacterComponent::~CharacterComponent() {
}

void CharacterComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {

	if (bIsInitialUpdate) {
		if (!m_Character || !m_Character->GetParentUser()) return;

		outBitStream.Write(m_ClaimCodes[0] != 0);
		if (m_ClaimCodes[0] != 0) outBitStream.Write(m_ClaimCodes[0]);
		outBitStream.Write(m_ClaimCodes[1] != 0);
		if (m_ClaimCodes[1] != 0) outBitStream.Write(m_ClaimCodes[1]);
		outBitStream.Write(m_ClaimCodes[2] != 0);
		if (m_ClaimCodes[2] != 0) outBitStream.Write(m_ClaimCodes[2]);
		outBitStream.Write(m_ClaimCodes[3] != 0);
		if (m_ClaimCodes[3] != 0) outBitStream.Write(m_ClaimCodes[3]);

		outBitStream.Write(m_Character->GetHairColor());
		outBitStream.Write(m_Character->GetHairStyle());
		outBitStream.Write<uint32_t>(0); //Default "head"
		outBitStream.Write(m_Character->GetShirtColor());
		outBitStream.Write(m_Character->GetPantsColor());
		outBitStream.Write(m_Character->GetShirtStyle());
		outBitStream.Write<uint32_t>(0); //Default "head color"
		outBitStream.Write(m_Character->GetEyebrows());
		outBitStream.Write(m_Character->GetEyes());
		outBitStream.Write(m_Character->GetMouth());
		outBitStream.Write<uint64_t>(m_Character->GetParentUser()->GetAccountID());
		outBitStream.Write(m_Character->GetLastLogin()); //Last login
		outBitStream.Write<uint64_t>(0); //"prop mod last display time"
		outBitStream.Write<uint64_t>(m_Uscore); //u-score
		outBitStream.Write0(); //Not free-to-play (disabled in DLU)

		//Stats:
		outBitStream.Write(m_CurrencyCollected);
		outBitStream.Write(m_BricksCollected);
		outBitStream.Write(m_SmashablesSmashed);
		outBitStream.Write(m_QuickBuildsCompleted);
		outBitStream.Write(m_EnemiesSmashed);
		outBitStream.Write(m_RocketsUsed);
		outBitStream.Write(m_MissionsCompleted);
		outBitStream.Write(m_PetsTamed);
		outBitStream.Write(m_ImaginationPowerUpsCollected);
		outBitStream.Write(m_LifePowerUpsCollected);
		outBitStream.Write(m_ArmorPowerUpsCollected);
		outBitStream.Write(m_MetersTraveled);
		outBitStream.Write(m_TimesSmashed);
		outBitStream.Write(m_TotalDamageTaken);
		outBitStream.Write(m_TotalDamageHealed);
		outBitStream.Write(m_TotalArmorRepaired);
		outBitStream.Write(m_TotalImaginationRestored);
		outBitStream.Write(m_TotalImaginationUsed);
		outBitStream.Write(m_DistanceDriven);
		outBitStream.Write(m_TimeAirborneInCar);
		outBitStream.Write(m_RacingImaginationPowerUpsCollected);
		outBitStream.Write(m_RacingImaginationCratesSmashed);
		outBitStream.Write(m_RacingCarBoostsActivated);
		outBitStream.Write(m_RacingTimesWrecked);
		outBitStream.Write(m_RacingSmashablesSmashed);
		outBitStream.Write(m_RacesFinished);
		outBitStream.Write(m_FirstPlaceRaceFinishes);

		// The world transition state, two bits: 0 none, 1 arriving by rocket, 2 leaving. The client's
		// LWOCharacterComponent::PostCharacterLoaded fades the screen in from white and pushes its
		// gameplay state again when it reads 0. A client that kept its scene gets 3, which nothing acts on.
		if (m_KeepClientScene) {
			outBitStream.Write1();
			outBitStream.Write1();
		} else {
			outBitStream.Write0();
			outBitStream.Write(m_IsLanding);
			if (m_IsLanding) {
				outBitStream.Write<uint16_t>(m_LastRocketConfig.size());
				for (uint16_t character : m_LastRocketConfig) {
					outBitStream.Write(character);
				}
			}
		}
	}

	// Live wrote the GM, current-activity and social blocks on every player construction (civilians included),
	// and afterwards only when they changed.
	const bool writeGMInfo = bIsInitialUpdate || m_DirtyGMInfo;
	outBitStream.Write(writeGMInfo);
	if (writeGMInfo) {
		outBitStream.Write(m_PvpEnabled);
		outBitStream.Write(m_IsGM);
		outBitStream.Write(m_GMLevel);
		outBitStream.Write(m_EditorEnabled);
		outBitStream.Write(m_EditorLevel);
		if (!bIsInitialUpdate) m_DirtyGMInfo = false;
	}

	const bool writeCurrentActivity = bIsInitialUpdate || m_DirtyCurrentActivity;
	outBitStream.Write(writeCurrentActivity);
	if (writeCurrentActivity) {
		outBitStream.Write(m_CurrentActivity);
		if (!bIsInitialUpdate) m_DirtyCurrentActivity = false;
	}

	const bool writeSocialInfo = bIsInitialUpdate || m_DirtySocialInfo;
	outBitStream.Write(writeSocialInfo);
	if (writeSocialInfo) {
		outBitStream.Write(m_GuildID);
		outBitStream.Write<uint8_t>(m_GuildName.size());
		for (const char16_t character : m_GuildName) outBitStream.Write<uint16_t>(character);

		outBitStream.Write(m_IsLEGOClubMember);
		outBitStream.Write(m_CountryCode);
		// Written once per change: the client redraws the name billboard each time it reads a guild name
		if (!bIsInitialUpdate) m_DirtySocialInfo = false;
	}
}

void CharacterComponent::SetCurrentActivity(const eGameActivity currentActivity) {
	m_CurrentActivity = currentActivity;
	m_DirtyCurrentActivity = true;
	// Live wrote the player's forced movement block (on rail, billboard) with every current-activity change
	auto* const forcedMovement = m_Parent->GetComponent<PlayerForcedMovementComponent>();
	if (forcedMovement) forcedMovement->RewriteInfo();
}

void CharacterComponent::LoadGuild() {
	// The chat server owns guilds (docs/Guilds.md); the character's is read when it loads and GUILD_GET_STATUS brings
	// changes. A name waiting for moderation is not shown to other players.
	const auto characterID = m_Character ? m_Character->GetObjectID() : m_Parent->GetObjectID();
	const auto member = Database::Get()->GetGuildMember(characterID);
	const auto guild = member ? Database::Get()->GetGuild(member->guildId) : std::nullopt;
	if (!guild) return;
	SetGuild(guild->id, guild->nameStatus == IGuilds::NAME_APPROVED ? GeneralUtils::UTF8ToUTF16(guild->name) : u"");
}

void CharacterComponent::SetGuild(const LWOOBJID guildID, const std::u16string& guildName) {
	if (m_GuildID == guildID && m_GuildName == guildName) return;
	m_GuildID = guildID;
	m_GuildName = guildName;
	m_DirtySocialInfo = true;
}

bool CharacterComponent::GetPvpEnabled() const {
	return m_PvpEnabled;
}

bool CharacterComponent::IsPvpTarget(const Entity& other) const {
	if (&other == m_Parent) return false;
	const auto* const otherCharacter = other.GetComponent<CharacterComponent>();
	if (!otherCharacter || !m_PvpEnabled || !otherCharacter->GetPvpEnabled()) return false;
	const auto team = MiniGameControlComponent::GetZoneTeam(m_Parent->GetObjectID());
	return team == 0 || team != MiniGameControlComponent::GetZoneTeam(other.GetObjectID());
}

void CharacterComponent::SetPvpEnabled(const bool value) {
	m_DirtyGMInfo = true;

	m_PvpEnabled = value;
}

void CharacterComponent::RefreshEditorLevel() {
	const auto* const parentUser = m_Character ? m_Character->GetParentUser() : nullptr;
	const auto accountLevel = parentUser ? parentUser->GetMaxGMLevel() : eGameMasterLevel::CIVILIAN;
	const auto editorGmLevel = Game::config ? GeneralUtils::TryParse<uint32_t>(Game::config->GetValue("editor_gm_level")).value_or(DEFAULT_EDITOR_GM_LEVEL) : DEFAULT_EDITOR_GM_LEVEL;
	const auto level = static_cast<eGameMasterLevel>(EditAttribute(accountLevel, editorGmLevel));
	if (level != m_EditorLevel) m_DirtyGMInfo = true;
	m_EditorLevel = level;
	m_EditorEnabled = level != eGameMasterLevel::CIVILIAN;
}

void CharacterComponent::SetGMLevel(eGameMasterLevel gmlevel) {
	m_DirtyGMInfo = true;
	if (gmlevel > eGameMasterLevel::CIVILIAN) m_IsGM = true;
	else m_IsGM = false;
	m_GMLevel = gmlevel;
}

void CharacterComponent::LoadFromSaveData(const tinyxml2::XMLDocument& doc) {
	// <res>: the world respawn checkpoints, read whether or not the save has a <char>
	// A world read more than once: the last one counts, the earlier ones are kept as read
	m_WorldRespawnCheckpoints.clear();
	m_ShadowedRespawnCheckpoints.Clear();
	const auto* const obj = doc.FirstChildElement("obj");
	if (const auto* const points = obj ? obj->FirstChildElement("res") : nullptr) {
		std::map<int32_t, const tinyxml2::XMLElement*> lastOfWorld;
		for (const auto* r = points->FirstChildElement("r"); r; r = r->NextSiblingElement("r")) {
			int32_t map = 0;
			r->QueryAttribute("w", &map);
			lastOfWorld[map] = r;
		}
		for (const auto* r = points->FirstChildElement("r"); r; r = r->NextSiblingElement("r")) {
			int32_t map = 0;
			r->QueryAttribute("w", &map);
			if (lastOfWorld[map] != r) {
				m_ShadowedRespawnCheckpoints.InsertEndChild(r->DeepClone(&m_ShadowedRespawnCheckpoints));
				continue;
			}
			NiPoint3 point = NiPoint3Constant::ZERO;
			r->QueryAttribute("x", &point.x);
			r->QueryAttribute("y", &point.y);
			r->QueryAttribute("z", &point.z);
			m_WorldRespawnCheckpoints[map] = point;
		}
	}

	auto* character = doc.FirstChildElement("obj")->FirstChildElement("char");
	if (!character) {
		LOG("Failed to find char tag while loading XML!");
		return;
	}

	// cc: the coins (none when it is missing or not a number, as the client reads it)
	m_Coins = 0;
	character->QueryAttribute("cc", &m_Coins);
	// cm: the most coins the player can hold, the largest int64 without it (the client reads it only when it is
	// there). Coins already above it stay until they change.
	m_MaxCoins = std::numeric_limits<int64_t>::max();
	character->QueryAttribute("cm", &m_MaxCoins);

	// <ue>: the unlocked emotes
	m_UnlockedEmotes.clear();
	m_RawEmoteEntries.clear();
	if (const auto* const emotes = character->FirstChildElement("ue")) {
		for (const auto* emote = emotes->FirstChildElement(); emote; emote = emote->NextSiblingElement()) {
			const auto* const id = emote->Attribute("id");
			const auto emoteID = id ? GeneralUtils::TryParse<int32_t>(id) : std::nullopt;
			if (emoteID) m_UnlockedEmotes.push_back(emoteID.value());
			else m_RawEmoteEntries.emplace_back(id ? std::optional<std::string>(id) : std::nullopt);
		}
	}
	if (character->QueryAttribute("rpt", &m_Reputation) == tinyxml2::XML_NO_ATTRIBUTE) {
		SetReputation(0);
	}

	auto* vl = character->FirstChildElement("vl");
	if (vl) LoadVisitedLevelsXml(*vl);
	character->QueryUnsigned64Attribute("co", &m_ClaimCodes[0]);
	character->QueryUnsigned64Attribute("co1", &m_ClaimCodes[1]);
	character->QueryUnsigned64Attribute("co2", &m_ClaimCodes[2]);
	character->QueryUnsigned64Attribute("co3", &m_ClaimCodes[3]);

	AwardClaimCodes();

	character->QueryInt64Attribute("ls", &m_Uscore);

	m_TooltipFlags = 0;
	character->QueryUnsigned64Attribute("ttip", &m_TooltipFlags);

	// Saves from before these were written have neither: a full day's votes, filled up at the next save
	m_VotesLeft = VOTES_PER_DAY;
	m_VoteDay = 0;
	character->QueryIntAttribute("v", &m_VotesLeft);
	character->QueryUnsigned64Attribute("vd", &m_VoteDay);

	// Load the statistics
	const auto* statisticsAttribute = character->FindAttribute("stt");
	if (statisticsAttribute) {
		InitializeStatisticsFromString(std::string(statisticsAttribute->Value()));
	} else {
		InitializeEmptyStatistics();
	}

	// Load the zone statistics
	m_ZoneStatistics = {};
	auto zoneStatistics = character->FirstChildElement("zs");

	if (zoneStatistics) {
		auto child = zoneStatistics->FirstChildElement();
		while (child) {
			ZoneStatistics statistics = {};

			child->QueryUnsigned64Attribute("ac", &statistics.m_AchievementsCollected);
			child->QueryInt64Attribute("bc", &statistics.m_BricksCollected);
			child->QueryUnsigned64Attribute("cc", &statistics.m_CoinsCollected);
			child->QueryUnsigned64Attribute("es", &statistics.m_EnemiesSmashed);
			child->QueryUnsigned64Attribute("qbc", &statistics.m_QuickBuildsCompleted);

			// A missing map is map 0, what a fresh entry has
			uint32_t mapID = 0;
			child->QueryAttribute("map", &mapID);

			m_ZoneStatistics.insert({ static_cast<LWOMAPID>(mapID), statistics });

			child = child->NextSiblingElement();
		}
	}

	m_LandingPending = character->BoolAttribute("lpnd", false);

	const tinyxml2::XMLAttribute* rocketConfig = character->FindAttribute("lcbp");

	if (rocketConfig) {
		m_LastRocketConfig = GeneralUtils::ASCIIToUTF16(rocketConfig->Value());
	} else {
		m_LastRocketConfig = u"";
	}

	//
	// Begin custom attributes
	//

	// Load the last rocket item ID
	const tinyxml2::XMLAttribute* lastRocketItemID = character->FindAttribute("lrid");
	if (lastRocketItemID) {
		m_LastRocketItemID = lastRocketItemID->Int64Value();
	}

	//
	// End custom attributes
	//

	if (m_GMLevel > eGameMasterLevel::CIVILIAN) {
		m_IsGM = true;
		m_DirtyGMInfo = true;
	}

	LoadGuild();

	// Play time as live saved it and the client reads it (LWOCharacterComponent::LoadFromSaveData): time is
	// the total before the session, stime the seconds of the session so far; the client shows their sum (SendMessage
	// GetTimePlayed). Saves from before stime was written hold everything in time.
	uint64_t timeBeforeSession = 0;
	character->QueryUnsigned64Attribute("time", &timeBeforeSession);
	double savedSessionTime = 0.0; // the client reads a float
	character->QueryDoubleAttribute("stime", &savedSessionTime);
	m_SessionTimePlayed = savedSessionTime > 0.0 ? static_cast<uint64_t>(savedSessionTime) : 0;
	m_TotalTimePlayed = timeBeforeSession + m_SessionTimePlayed;

	// A session starts when the character is picked on the character list; live's llog (and time) changed there and
	// stayed over the session's world transfers. A save of another login: its session is over, a new one starts at 0.
	uint64_t savedSessionLogin = 0;
	character->QueryUnsigned64Attribute("llog", &savedSessionLogin);
	const auto sessionLogin = m_Character ? m_Character->GetSessionLogin() : 0;
	if (sessionLogin != 0 && sessionLogin != savedSessionLogin) m_SessionTimePlayed = 0;

	if (!m_Character) return;

	// Arriving by rocket: the launchpad that sent the player here marked it (SetLandingPending). The mark is spent
	// by this load, so the next save leaves it out, and the landing needs the rocket's parts to show.
	m_IsLanding = m_LandingPending && !m_LastRocketConfig.empty();
	m_LandingPending = false;
}

void CharacterComponent::WriteSaveData(tinyxml2::XMLDocument& doc) {
	// <char><ue>, written first and moved to the end of <char> (the <vl> and <zs> below follow it), with or without <mf>
	auto* const obj = doc.FirstChildElement("obj");
	if (auto* const characterElement = obj ? obj->FirstChildElement("char") : nullptr) {
		// cc: the coins, with or without <mf> (the save keeps it after gm, made there when missing)
		characterElement->SetAttribute("cc", m_Coins);

		auto* emotes = characterElement->FirstChildElement("ue");
		if (!emotes) emotes = doc.NewElement("ue");
		emotes->DeleteChildren();
		for (const auto emoteID : m_UnlockedEmotes) emotes->InsertNewChildElement("e")->SetAttribute("id", emoteID);
		for (const auto& raw : m_RawEmoteEntries) {
			auto* const emote = emotes->InsertNewChildElement("e");
			if (raw) emote->SetAttribute("id", raw->c_str());
		}
		characterElement->LinkEndChild(emotes);
	}

	// <res>: the save keeps it after <flag> (made there when missing), with or without <mf>
	if (obj) {
		auto* points = obj->FirstChildElement("res");
		if (!points) {
			points = doc.NewElement("res");
			obj->LinkEndChild(points);
		}
		points->DeleteChildren();
		for (const auto* r = m_ShadowedRespawnCheckpoints.FirstChildElement(); r; r = r->NextSiblingElement()) {
			points->InsertEndChild(r->DeepClone(&doc));
		}
		for (const auto& [map, point] : m_WorldRespawnCheckpoints) {
			auto* const r = doc.NewElement("r");
			r->SetAttribute("w", map);
			r->SetAttribute("x", point.x);
			r->SetAttribute("y", point.y);
			r->SetAttribute("z", point.z);
			points->LinkEndChild(r);
		}
	}

	tinyxml2::XMLElement* minifig = doc.FirstChildElement("obj")->FirstChildElement("mf");
	if (!minifig) {
		LOG("Failed to find mf tag while updating XML!");
		return;
	}

	// write minifig information that might have been changed by commands

	minifig->SetAttribute("es", m_Character->GetEyebrows());
	minifig->SetAttribute("ess", m_Character->GetEyes());
	minifig->SetAttribute("hc", m_Character->GetHairColor());
	minifig->SetAttribute("hs", m_Character->GetHairStyle());
	minifig->SetAttribute("l", m_Character->GetPantsColor());
	minifig->SetAttribute("lh", m_Character->GetLeftHand());
	minifig->SetAttribute("ms", m_Character->GetMouth());
	minifig->SetAttribute("rh", m_Character->GetRightHand());
	minifig->SetAttribute("t", m_Character->GetShirtColor());

	// done with minifig

	tinyxml2::XMLElement* character = doc.FirstChildElement("obj")->FirstChildElement("char");
	if (!character) {
		LOG("Failed to find char tag while updating XML!");
		return;
	}

	auto* vl = character->FirstChildElement("vl");
	if (!vl) vl = character->InsertNewChildElement("vl");
	UpdateVisitedLevelsXml(*vl);

	if (m_ClaimCodes[0] != 0) character->SetAttribute("co", m_ClaimCodes[0]);
	if (m_ClaimCodes[1] != 0) character->SetAttribute("co1", m_ClaimCodes[1]);
	if (m_ClaimCodes[2] != 0) character->SetAttribute("co2", m_ClaimCodes[2]);
	if (m_ClaimCodes[3] != 0) character->SetAttribute("co3", m_ClaimCodes[3]);

	character->SetAttribute("ls", m_Uscore);
	// Live wrote ttip on every character, 0 when no tooltip was flagged
	character->SetAttribute("ttip", m_TooltipFlags);
	// Live wrote these on every character (450 of 450 saves that had been saved once); the client reads them in
	// LWOCharacterComponent::LoadFromSaveData.
	// cm, the most coins the character can hold (GetMaxCoins): always 9223372036854775807 on live, the client's own
	// value without it. One that is already in the save is left as it is.
	if (!character->FindAttribute("cm")) character->SetAttribute("cm", m_MaxCoins);
	// edit, the editor level: the client takes anything but 0 as the editor being on. The account's GM level for an
	// account at editor_gm_level (9 unless set) or above, 0 for everyone else
	RefreshEditorLevel();
	character->SetAttribute("edit", static_cast<uint32_t>(m_EditorLevel));
	// mldt, when the property moderation notice was last shown: not kept here, 0 as on most live saves
	if (!character->FindAttribute("mldt")) character->SetAttribute("mldt", 0);
	// gid and gn, the guild (0 and empty without one)
	character->SetAttribute("gid", static_cast<int64_t>(m_GuildID));
	character->SetAttribute("gn", GeneralUtils::UTF16ToWTF8(m_GuildName).c_str());
	// v and vd, the votes left and the day they are for: a new day fills them up
	const uint64_t today = static_cast<uint64_t>(std::time(nullptr)) / 86400;
	if (m_VoteDay != today) {
		m_VotesLeft = VOTES_PER_DAY;
		m_VoteDay = today;
	}
	character->SetAttribute("v", m_VotesLeft);
	character->SetAttribute("vd", m_VoteDay);
	// lrx.., the last respawn point reached, once one was reached in this world
	if (m_respawnPos != NiPoint3Constant::ZERO) {
		character->SetAttribute("lrx", m_respawnPos.x);
		character->SetAttribute("lry", m_respawnPos.y);
		character->SetAttribute("lrz", m_respawnPos.z);
		character->SetAttribute("lrrx", m_respawnRot.x);
		character->SetAttribute("lrry", m_respawnRot.y);
		character->SetAttribute("lrrz", m_respawnRot.z);
		character->SetAttribute("lrrw", m_respawnRot.w);
	}
	// Custom attribute to keep track of reputation.
	character->SetAttribute("rpt", GetReputation());
	character->SetAttribute("stt", StatisticsToString().c_str());

	// Set the zone statistics of the form <zs><s/> ... <s/></zs>
	auto zoneStatistics = character->FirstChildElement("zs");
	if (!zoneStatistics) zoneStatistics = doc.NewElement("zs");
	zoneStatistics->DeleteChildren();

	for (auto pair : m_ZoneStatistics) {
		auto zoneStatistic = doc.NewElement("s");

		zoneStatistic->SetAttribute("map", pair.first);
		zoneStatistic->SetAttribute("ac", pair.second.m_AchievementsCollected);
		zoneStatistic->SetAttribute("bc", pair.second.m_BricksCollected);
		zoneStatistic->SetAttribute("cc", pair.second.m_CoinsCollected);
		zoneStatistic->SetAttribute("es", pair.second.m_EnemiesSmashed);
		zoneStatistic->SetAttribute("qbc", pair.second.m_QuickBuildsCompleted);

		zoneStatistics->LinkEndChild(zoneStatistic);
	}

	character->LinkEndChild(zoneStatistics);

	if (!m_LastRocketConfig.empty()) {
		std::string config = GeneralUtils::UTF16ToWTF8(m_LastRocketConfig);
		character->SetAttribute("lcbp", config.c_str());
	} else {
		character->DeleteAttribute("lcbp");
	}

	//
	// Begin custom attributes
	//

	// Store last rocket item ID
	character->SetAttribute("lrid", m_LastRocketItemID);

	// A launch whose landing the next load has not shown yet
	if (m_LandingPending) character->SetAttribute("lpnd", true);
	else character->DeleteAttribute("lpnd");

	//
	// End custom attributes
	//

	auto newUpdateTimestamp = std::time(nullptr);
	LOG("Time since last save: %d", newUpdateTimestamp - m_LastUpdateTimestamp);

	const auto sinceLastSave = newUpdateTimestamp > m_LastUpdateTimestamp ? static_cast<uint64_t>(newUpdateTimestamp - m_LastUpdateTimestamp) : 0;
	m_TotalTimePlayed += sinceLastSave;
	m_SessionTimePlayed += sinceLastSave;
	// As live: the total before this session and the session's seconds (see LoadFromSaveData); their sum is the total
	character->SetAttribute("time", m_TotalTimePlayed - m_SessionTimePlayed);
	character->SetAttribute("stime", m_SessionTimePlayed);
	if (m_Character && m_Character->GetSessionLogin() != 0) character->SetAttribute("llog", m_Character->GetSessionLogin());

	m_LastUpdateTimestamp = newUpdateTimestamp;
}

void CharacterComponent::SetBillboardVisible(const bool visible) {
	if (m_BillboardVisible == visible) return;
	m_BillboardVisible = visible;

	GameMessages::SetNameBillboardState billboardState;
	billboardState.target = m_Parent->GetObjectID();
	billboardState.Send(UNASSIGNED_SYSTEM_ADDRESS);

	if (!visible) return;

	// The GameMessage we send for turning the nameplate off just deletes the BillboardSubcomponent from the parent component.
	// Because that same message does not allow for custom parameters, we need to create the BillboardSubcomponent a different way
	// This workaround involves sending an unrelated GameMessage that does not apply to player entites,
	// but forces the client to create the necessary SubComponent that controls the billboard.
	GameMessages::ShowBillboardInteractIcon interactIcon;
	interactIcon.target = m_Parent->GetObjectID();
	interactIcon.Send(UNASSIGNED_SYSTEM_ADDRESS);

	// Now turn off the billboard for the owner.
	GameMessages::SetNameBillboardState ownerBillboardState;
	ownerBillboardState.target = m_Parent->GetObjectID();
	ownerBillboardState.Send(m_Parent->GetSystemAddress());
}

const NiPoint3& CharacterComponent::GetRespawnPoint(const LWOMAPID map) const {
	const auto it = m_WorldRespawnCheckpoints.find(map);
	return it == m_WorldRespawnCheckpoints.end() ? NiPoint3Constant::ZERO : it->second;
}

void CharacterComponent::UnlockEmote(const int32_t emoteID) {
	m_UnlockedEmotes.push_back(emoteID);
	GameMessages::SetEmoteLockState lockState;
	lockState.target = m_Parent->GetObjectID();
	lockState.bLock = false;
	lockState.emoteID = emoteID;
	lockState.SendToClient(m_Parent->GetSystemAddress());
}

void CharacterComponent::SetTooltipFlag(const int32_t tooltip, const bool flag) {
	if (tooltip > 127) return;
	// x86 64-bit shifts (__allshl) by 64 or more give 0; the shift count is the tooltip's low byte
	const auto shift = static_cast<uint8_t>(tooltip);
	const auto shifted = [shift](const uint64_t value) { return shift < 64 ? value << shift : 0; };
	if (flag) m_TooltipFlags |= shifted(1);
	else m_TooltipFlags &= shifted(~uint64_t{ 1 });
}

void CharacterComponent::SetLastRocketConfig(std::u16string config) {
	m_LastRocketConfig = config;
}

Item* CharacterComponent::GetRocket(Entity* player) {
	Item* rocket = nullptr;

	auto* inventoryComponent = player->GetComponent<InventoryComponent>();

	if (!inventoryComponent) return rocket;

	// Select the rocket
	if (!rocket) {
		rocket = inventoryComponent->FindItemById(GetLastRocketItemID());
	}

	if (!rocket) {
		rocket = inventoryComponent->FindItemByLot(6416);
	}

	if (!rocket) {
		LOG("Unable to find rocket to equip!");
		return rocket;
	}
	return rocket;
}

Item* CharacterComponent::RocketEquip(Entity* player) {
	Item* rocket = GetRocket(player);
	if (!rocket) return rocket;

	// build and define the rocket config
	for (const auto& data : rocket->GetConfig().values | std::views::values) {
		if (data->GetKey() == u"assemblyPartLOTs") {
			std::string newRocketStr = data->GetValueAsString() + ";";
			GeneralUtils::ReplaceInString(newRocketStr, "+", ";");
			SetLastRocketConfig(GeneralUtils::ASCIIToUTF16(newRocketStr));
		}
	}

	// Store the last used rocket item's ID
	SetLastRocketItemID(rocket->GetId());
	// carry the rocket
	rocket->Equip(true);
	return rocket;
}

void CharacterComponent::RocketUnEquip(Entity* player) {
	Item* rocket = GetRocket(player);
	if (!rocket) return;
	// We don't want to carry it anymore
	rocket->UnEquip();
}

void CharacterComponent::TrackMissionCompletion(bool isAchievement) {
	// Achievements are tracked separately for the zone
	if (isAchievement) {
		const auto mapID = Game::zoneManager->GetZoneID().GetMapID();
		GetZoneStatisticsForMap(mapID).m_AchievementsCollected++;
	} else {
		UpdatePlayerStatistic(MissionsCompleted);
	}
}

void CharacterComponent::SendZoneStatisticIncrement(const std::u16string& statName) const {
	GameMessages::ModifyPlayerZoneStatistic statistic;
	statistic.target = m_Parent->GetObjectID();
	statistic.bSet = false;
	statistic.statName = statName;
	statistic.statValue = 1;
	statistic.zoneID = Game::zoneManager->GetZoneID().GetMapID();
	statistic.SendToClient(m_Parent->GetSystemAddress());
}

void CharacterComponent::TrackLOTCollection(LOT lot) {
	const auto statistic = GetPowerUpStatistic(lot);
	if (statistic) UpdatePlayerStatistic(statistic.value());
}

std::optional<StatisticID> CharacterComponent::GetPowerUpStatistic(const LOT lot) {
	static std::unordered_map<LOT, std::optional<StatisticID>> cache;
	const auto cached = cache.find(lot);
	if (cached != cache.end()) return cached->second;

	std::optional<StatisticID> statistic;

	// A power-up counts towards the statistic of what its pickup skill restores
	// (e.g. Imagination Powerup 2 points: skill 129 -> Imagination behavior)
	const auto& object = CDClientManager::GetTable<CDObjectsTable>()->GetByID(lot);
	if (object.id != 0 && object.type == "Powerup") {
		auto* const skillTable = CDClientManager::GetTable<CDSkillBehaviorTable>();
		auto* const parameterTable = CDClientManager::GetTable<CDBehaviorParameterTable>();

		std::vector<uint32_t> toVisit;
		for (const auto& skill : CDClientManager::GetTable<CDObjectSkillsTable>()->Get(lot)) {
			toVisit.push_back(skillTable->GetSkillByID(skill.skillID).behaviorID);
		}

		std::set<uint32_t> visited;
		while (!toVisit.empty() && !statistic) {
			const auto behaviorID = toVisit.back();
			toVisit.pop_back();
			if (behaviorID == 0 || !visited.insert(behaviorID).second) continue;

			switch (Behavior::GetBehaviorTemplate(behaviorID)) {
			case BehaviorTemplate::IMAGINATION: statistic = ImaginationPowerUpsCollected; break;
			case BehaviorTemplate::REPAIR_ARMOR: statistic = ArmorPowerUpsCollected; break;
			case BehaviorTemplate::HEAL: statistic = LifePowerUpsCollected; break;
			default:
				// Parameters that are behaviors (e.g. "action", "behavior 1") lead further down the tree
				for (const auto& [name, value] : parameterTable->GetParametersByBehaviorID(behaviorID)) {
					if (value > 0.0f && (name == "action" || name.starts_with("behavior "))) toVisit.push_back(static_cast<uint32_t>(value));
				}
				break;
			}
		}
	}

	cache.emplace(lot, statistic);
	return statistic;
}

void CharacterComponent::TrackHealthDelta(int32_t health) {
	// Live sent no TotalDamageHealed or TotalDamageTaken of 0
	if (health > 0) {
		UpdatePlayerStatistic(TotalDamageHealed, health);
	} else if (health < 0) {
		UpdatePlayerStatistic(TotalDamageTaken, -health);
	}
}

void CharacterComponent::TrackImaginationDelta(int32_t imagination) {
	if (imagination >= 0) {
		UpdatePlayerStatistic(TotalImaginationRestored, imagination);
	} else {
		UpdatePlayerStatistic(TotalImaginationUsed, -imagination);
	}
}

void CharacterComponent::TrackArmorDelta(int32_t armor) {
	if (armor >= 0) {
		UpdatePlayerStatistic(TotalArmorRepaired, armor);
	}
}

void CharacterComponent::TrackItemsAdded(eInventoryType inventoryType, uint32_t count) {
	if (inventoryType == eInventoryType::BRICKS && count > 0) UpdatePlayerStatistic(BricksCollected, count);
}

void CharacterComponent::TrackQuickBuildComplete() {
	UpdatePlayerStatistic(QuickBuildsCompleted);

	const auto mapID = Game::zoneManager->GetZoneID().GetMapID();
	GetZoneStatisticsForMap(mapID).m_QuickBuildsCompleted++;
}

void CharacterComponent::TrackRaceCompleted(bool won) {
	UpdatePlayerStatistic(RacesFinished);
	if (won)
		UpdatePlayerStatistic(FirstPlaceRaceFinishes);
}

void CharacterComponent::TrackPositionUpdate(const NiPoint3& newPosition) {
	const auto distance = NiPoint3::Distance(newPosition, m_Parent->GetPosition());
	if (!std::isfinite(distance)) return;

	// Whole meters count at once; the parts of a meter add up
	auto& remainder = m_IsRacing ? m_DrivenRemainder : m_MetersRemainder;
	remainder += distance;
	const auto meters = static_cast<uint64_t>(remainder);
	remainder -= static_cast<float>(meters);

	if (m_IsRacing) {
		const auto now = std::chrono::steady_clock::now();
		if (m_LastDrivenUpdate != std::chrono::steady_clock::time_point{}) m_DrivenSinceSend += std::chrono::duration<float>(now - m_LastDrivenUpdate).count();
		m_LastDrivenUpdate = now;
		if (meters > 0) UpdatePlayerStatistic(DistanceDriven, meters);
		m_UnsentDriven += meters;
		if (m_DrivenSinceSend >= DISTANCE_DRIVEN_INTERVAL) {
			SendPlayerStatistic(DistanceDriven, m_UnsentDriven);
			m_UnsentDriven = 0;
			m_DrivenSinceSend = 0.0f;
		}
	} else {
		if (meters > 0) UpdatePlayerStatistic(MetersTraveled, meters);
		m_UnsentMeters += meters;
		if (m_UnsentMeters >= METERS_TRAVELED_BATCH) {
			SendPlayerStatistic(MetersTraveled, m_UnsentMeters);
			m_UnsentMeters = 0;
		}
	}
}

void CharacterComponent::FlushMovementStatistics() {
	if (m_UnsentDriven > 0) SendPlayerStatistic(DistanceDriven, m_UnsentDriven);
	SendPlayerStatistic(MetersTraveled, m_UnsentMeters);
	m_UnsentDriven = 0;
	m_UnsentMeters = 0;
	m_DrivenSinceSend = 0.0f;
}

void CharacterComponent::SendPlayerStatistic(StatisticID updateID, uint64_t updateValue) const {
	if (m_SystemAddress == UNASSIGNED_SYSTEM_ADDRESS) return;
	GameMessages::UpdatePlayerStatistic statistic;
	statistic.target = m_Parent->GetObjectID();
	statistic.updateID = static_cast<int32_t>(updateID);
	statistic.updateValue = static_cast<int64_t>(updateValue);
	statistic.SendToClient(m_SystemAddress);
}

void CharacterComponent::HandleZoneStatisticsUpdate(LWOMAPID zoneID, const std::u16string& name, int32_t value) {
	auto zoneStatistics = &GetZoneStatisticsForMap(zoneID);

	// The client's per-zone counts; the passport totals are the server's (UpdatePlayerStatistic), so they aren't
	// counted twice
	if (name == u"BricksCollected") {
		zoneStatistics->m_BricksCollected += value;
	} else if (name == u"CoinsCollected") {
		zoneStatistics->m_CoinsCollected += value;
	} else if (name == u"EnemiesSmashed") {
		zoneStatistics->m_EnemiesSmashed += value;
	}
}

void CharacterComponent::UpdatePlayerStatistic(StatisticID updateID, uint64_t updateValue, bool fromClient) {
	if (!fromClient) EconomyLedger::RecordStat(m_Parent, updateID, updateValue);

	switch (updateID) {
	case CurrencyCollected:
		m_CurrencyCollected += updateValue;
		break;
	case BricksCollected:
		m_BricksCollected += updateValue;
		break;
	case SmashablesSmashed:
		m_SmashablesSmashed += updateValue;
		break;
	case QuickBuildsCompleted:
		m_QuickBuildsCompleted += updateValue;
		break;
	case EnemiesSmashed:
		m_EnemiesSmashed += updateValue;
		break;
	case RocketsUsed:
		m_RocketsUsed += updateValue;
		break;
	case MissionsCompleted:
		m_MissionsCompleted += updateValue;
		break;
	case PetsTamed:
		m_PetsTamed += updateValue;
		break;
	case ImaginationPowerUpsCollected:
		m_ImaginationPowerUpsCollected += updateValue;
		break;
	case LifePowerUpsCollected:
		m_LifePowerUpsCollected += updateValue;
		break;
	case ArmorPowerUpsCollected:
		m_ArmorPowerUpsCollected += updateValue;
		break;
	case MetersTraveled:
		m_MetersTraveled += updateValue;
		break;
	case TimesSmashed:
		m_TimesSmashed += updateValue;
		break;
	case TotalDamageTaken:
		m_TotalDamageTaken += updateValue;
		break;
	case TotalDamageHealed:
		m_TotalDamageHealed += updateValue;
		break;
	case TotalArmorRepaired:
		m_TotalArmorRepaired += updateValue;
		break;
	case TotalImaginationRestored:
		m_TotalImaginationRestored += updateValue;
		break;
	case TotalImaginationUsed:
		m_TotalImaginationUsed += updateValue;
		break;
	case DistanceDriven:
		m_DistanceDriven += updateValue;
		break;
	case TimeAirborneInCar:
		m_TimeAirborneInCar += updateValue;
		break;
	case RacingImaginationPowerUpsCollected:
		m_RacingImaginationPowerUpsCollected += updateValue;
		break;
	case RacingImaginationCratesSmashed:
		m_RacingImaginationCratesSmashed += updateValue;
		break;
	case RacingCarBoostsActivated:
		m_RacingCarBoostsActivated += updateValue;
		break;
	case RacingTimesWrecked:
		m_RacingTimesWrecked += updateValue;
		break;
	case RacingSmashablesSmashed:
		m_RacingSmashablesSmashed += updateValue;
		break;
	case RacesFinished:
		m_RacesFinished += updateValue;
		break;
	case FirstPlaceRaceFinishes:
		m_FirstPlaceRaceFinishes += updateValue;
		break;
	default:
		break;
	}

	// Live told the client at once; the meters go out in batches (TrackPositionUpdate)
	if (!fromClient && updateID != MetersTraveled && updateID != DistanceDriven) SendPlayerStatistic(updateID, updateValue);
}

void CharacterComponent::InitializeStatisticsFromString(const std::string& statisticsString) {
	auto split = GeneralUtils::SplitString(statisticsString, ';');

	m_CurrencyCollected = GetStatisticFromSplit(split, 0);
	m_BricksCollected = GetStatisticFromSplit(split, 1);
	m_SmashablesSmashed = GetStatisticFromSplit(split, 2);
	m_QuickBuildsCompleted = GetStatisticFromSplit(split, 3);
	m_EnemiesSmashed = GetStatisticFromSplit(split, 4);
	m_RocketsUsed = GetStatisticFromSplit(split, 5);
	m_MissionsCompleted = GetStatisticFromSplit(split, 6);
	m_PetsTamed = GetStatisticFromSplit(split, 7);
	m_ImaginationPowerUpsCollected = GetStatisticFromSplit(split, 8);
	m_LifePowerUpsCollected = GetStatisticFromSplit(split, 9);
	m_ArmorPowerUpsCollected = GetStatisticFromSplit(split, 10);
	m_MetersTraveled = GetStatisticFromSplit(split, 11);
	m_TimesSmashed = GetStatisticFromSplit(split, 12);
	m_TotalDamageTaken = GetStatisticFromSplit(split, 13);
	m_TotalDamageHealed = GetStatisticFromSplit(split, 14);
	m_TotalArmorRepaired = GetStatisticFromSplit(split, 15);
	m_TotalImaginationRestored = GetStatisticFromSplit(split, 16);
	m_TotalImaginationUsed = GetStatisticFromSplit(split, 17);
	m_DistanceDriven = GetStatisticFromSplit(split, 18);
	m_TimeAirborneInCar = GetStatisticFromSplit(split, 19); // WONTFIX
	m_RacingImaginationPowerUpsCollected = GetStatisticFromSplit(split, 20);
	m_RacingImaginationCratesSmashed = GetStatisticFromSplit(split, 21);
	m_RacingCarBoostsActivated = GetStatisticFromSplit(split, 22);
	m_RacingTimesWrecked = GetStatisticFromSplit(split, 23);
	m_RacingSmashablesSmashed = GetStatisticFromSplit(split, 24);
	m_RacesFinished = GetStatisticFromSplit(split, 25);
	m_FirstPlaceRaceFinishes = GetStatisticFromSplit(split, 26);
}

void CharacterComponent::InitializeEmptyStatistics() {
	m_CurrencyCollected = 0;
	m_BricksCollected = 0;
	m_SmashablesSmashed = 0;
	m_QuickBuildsCompleted = 0;
	m_EnemiesSmashed = 0;
	m_RocketsUsed = 0;
	m_MissionsCompleted = 0;
	m_PetsTamed = 0;
	m_ImaginationPowerUpsCollected = 0;
	m_LifePowerUpsCollected = 0;
	m_ArmorPowerUpsCollected = 0;
	m_MetersTraveled = 0;
	m_TimesSmashed = 0;
	m_TotalDamageTaken = 0;
	m_TotalDamageHealed = 0;
	m_TotalArmorRepaired = 0;
	m_TotalImaginationRestored = 0;
	m_TotalImaginationUsed = 0;
	m_DistanceDriven = 0;
	m_TimeAirborneInCar = 0;
	m_RacingImaginationPowerUpsCollected = 0;
	m_RacingImaginationCratesSmashed = 0;
	m_RacingCarBoostsActivated = 0;
	m_RacingTimesWrecked = 0;
	m_RacingSmashablesSmashed = 0;
	m_RacesFinished = 0;
	m_FirstPlaceRaceFinishes = 0;
}

std::string CharacterComponent::StatisticsToString() const {
	std::stringstream result;
	result << std::to_string(m_CurrencyCollected) << ';'
		<< std::to_string(m_BricksCollected) << ';'
		<< std::to_string(m_SmashablesSmashed) << ';'
		<< std::to_string(m_QuickBuildsCompleted) << ';'
		<< std::to_string(m_EnemiesSmashed) << ';'
		<< std::to_string(m_RocketsUsed) << ';'
		<< std::to_string(m_MissionsCompleted) << ';'
		<< std::to_string(m_PetsTamed) << ';'
		<< std::to_string(m_ImaginationPowerUpsCollected) << ';'
		<< std::to_string(m_LifePowerUpsCollected) << ';'
		<< std::to_string(m_ArmorPowerUpsCollected) << ';'
		<< std::to_string(m_MetersTraveled) << ';'
		<< std::to_string(m_TimesSmashed) << ';'
		<< std::to_string(m_TotalDamageTaken) << ';'
		<< std::to_string(m_TotalDamageHealed) << ';'
		<< std::to_string(m_TotalArmorRepaired) << ';'
		<< std::to_string(m_TotalImaginationRestored) << ';'
		<< std::to_string(m_TotalImaginationUsed) << ';'
		<< std::to_string(m_DistanceDriven) << ';'
		<< std::to_string(m_TimeAirborneInCar) << ';'
		<< std::to_string(m_RacingImaginationPowerUpsCollected) << ';'
		<< std::to_string(m_RacingImaginationCratesSmashed) << ';'
		<< std::to_string(m_RacingCarBoostsActivated) << ';'
		<< std::to_string(m_RacingTimesWrecked) << ';'
		<< std::to_string(m_RacingSmashablesSmashed) << ';'
		<< std::to_string(m_RacesFinished) << ';'
		<< std::to_string(m_FirstPlaceRaceFinishes) << ';';

	return result.str();
}

uint64_t CharacterComponent::GetStatisticFromSplit(const std::vector<std::string>& split, const uint32_t index) {
	uint64_t toReturn = 0;
	if (index < split.size()) {
		const auto parsed = GeneralUtils::TryParse<uint64_t>(split[index]);
		if (parsed) toReturn = *parsed;
	}
	
	return toReturn;
}

ZoneStatistics& CharacterComponent::GetZoneStatisticsForMap(LWOMAPID mapID) {
	auto stats = m_ZoneStatistics.find(mapID);
	if (stats == m_ZoneStatistics.end())
		m_ZoneStatistics.insert({ mapID, {0, 0, 0, 0, 0 } });
	return m_ZoneStatistics.at(mapID);
}

void CharacterComponent::AddVentureVisionEffect(std::string ventureVisionType) {
	const auto ventureVisionTypeIterator = m_ActiveVentureVisionEffects.find(ventureVisionType);

	if (ventureVisionTypeIterator != m_ActiveVentureVisionEffects.end()) {
		ventureVisionTypeIterator->second = ++ventureVisionTypeIterator->second;
	} else {
		// If the effect it not found, insert it into the active effects.
		m_ActiveVentureVisionEffects.insert(std::make_pair(ventureVisionType, 1U));
	}

	UpdateClientMinimap(true, ventureVisionType);
}

void CharacterComponent::RemoveVentureVisionEffect(std::string ventureVisionType) {
	const auto ventureVisionTypeIterator = m_ActiveVentureVisionEffects.find(ventureVisionType);

	if (ventureVisionTypeIterator != m_ActiveVentureVisionEffects.end()) {
		ventureVisionTypeIterator->second = --ventureVisionTypeIterator->second;
		UpdateClientMinimap(ventureVisionTypeIterator->second != 0U, ventureVisionType);
	}
}

void CharacterComponent::UpdateClientMinimap(bool showFaction, std::string ventureVisionType) const {
	if (!m_Parent) return;
	AMFArrayValue arrayToSend;
	arrayToSend.Insert(ventureVisionType, showFaction);
	GameMessages::UIMessageServerToSingleClient uiMessage;
	uiMessage.target = m_Parent->GetObjectID();
	uiMessage.strMessageName = "SetFactionVisibility";
	uiMessage.args = std::move(arrayToSend);
	uiMessage.SendToClient(m_Parent ? m_Parent->GetSystemAddress() : UNASSIGNED_SYSTEM_ADDRESS);
}

void CharacterComponent::ResendVentureVision() const {
	for (const auto& [ventureVisionType, count] : m_ActiveVentureVisionEffects) {
		if (count > 0) UpdateClientMinimap(true, ventureVisionType);
	}
}

void CharacterComponent::AwardClaimCodes() {
	if (!m_Parent || !m_Parent->GetCharacter()) return;
	auto* user = m_Parent->GetCharacter()->GetParentUser();
	if (!user) return;

	auto rewardCodes = Database::Get()->GetRewardCodesByAccountID(user->GetAccountID());
	if (rewardCodes.empty()) return;

	auto* cdrewardCodes = CDClientManager::GetTable<CDRewardCodesTable>();
	for (auto const rewardCode : rewardCodes) {
		LOG_DEBUG("Processing RewardCode %i", rewardCode);
		const uint32_t rewardCodeIndex = rewardCode >> 6;
		const uint32_t bitIndex = rewardCode % 64;
		if (GeneralUtils::CheckBit(m_ClaimCodes[rewardCodeIndex], bitIndex)) continue;
		m_ClaimCodes[rewardCodeIndex] = GeneralUtils::SetBit(m_ClaimCodes[rewardCodeIndex], bitIndex);

		// Don't send it on this one since it's default and the mail doesn't make sense
		if (rewardCode == 30) continue;

		auto attachmentLOT = cdrewardCodes->GetAttachmentLOT(rewardCode);
		std::ostringstream subject;
		subject << "%[RewardCodes_" << rewardCode << "_subjectText]";
		std::ostringstream body;
		body << "%[RewardCodes_" << rewardCode << "_bodyText]";
		Mail::SendMail(m_Parent, subject.str(), body.str(), attachmentLOT, 1);
	}
}

void CharacterComponent::SendZoneTransferNotice(const LWOMAPID zoneID, const LWOCLONEID cloneID) const {
	const auto player = m_Parent->GetObjectID();
	const auto spawnPoint = m_Character ? GeneralUtils::ASCIIToUTF16(m_Character->GetTargetScene()) : u"";

	GameMessages::NotifyClientFlagChange flag;
	flag.target = player;
	flag.iFlagID = static_cast<uint32_t>(ePlayerFlag::BEGINNING_ZONE_SUMMARY_DISPLAYED);
	flag.bFlag = true;
	flag.SendToClient(m_SystemAddress);

	GameMessages::TransferToZone transfer;
	transfer.target = player;
	transfer.bCheckTransferAllowed = true;
	transfer.cloneID = cloneID;
	transfer.spawnPoint = spawnPoint;
	transfer.zoneID = zoneID;
	transfer.SendToClient(m_SystemAddress);

	GameMessages::TransferToZoneCheckedIM checked;
	checked.target = player;
	checked.bIsThereaQueue = false;
	checked.cloneID = cloneID;
	checked.spawnPoint = spawnPoint;
	checked.zoneID = zoneID;
	checked.SendToClient(m_SystemAddress);

	flag.bFlag = false;
	flag.SendToClient(m_SystemAddress);
}

void CharacterComponent::SendPlayerReady(const Entity* const zoneControl) const {
	GameMessages::PlayerReady playerReady;
	playerReady.target = m_Parent->GetObjectID();
	playerReady.SendToClient(m_SystemAddress);
	if (!zoneControl) return;
	playerReady.target = zoneControl->GetObjectID();
	playerReady.SendToClient(m_SystemAddress);
}

void CharacterComponent::SendDoneLoading(const NiPoint3& spawnPosition, const NiQuaternion& spawnRotation) const {
	GameMessages::ServerDoneLoadingAllObjects doneLoading;
	doneLoading.target = m_Parent->GetObjectID();
	doneLoading.SendToClient(m_SystemAddress);

	const auto& savedCheckpoint = GetRespawnPoint(Game::zoneManager->GetZone()->GetWorldID());
	GameMessages::PlayerReachedRespawnCheckpoint checkpoint;
	checkpoint.target = m_Parent->GetObjectID();
	const bool hasSavedCheckpoint = savedCheckpoint != NiPoint3Constant::ZERO;
	checkpoint.pos = hasSavedCheckpoint ? savedCheckpoint : spawnPosition;
	checkpoint.rot = hasSavedCheckpoint ? QuatUtils::IDENTITY : spawnRotation;
	checkpoint.SendToClient(m_SystemAddress);
}

void CharacterComponent::SendToZone(LWOMAPID zoneId, LWOCLONEID cloneId) const {
	const auto objid = m_Parent->GetObjectID();

	// Leaving an activity's world: off its local team, told so as they go (live)
	if (auto* const teams = m_Parent->GetComponent<TeamsComponent>()) teams->LeaveLocalTeam(true);

	ZoneInstanceManager::Instance()->RequestZoneTransfer(Game::server, zoneId, cloneId, false, [objid](bool mythranShift, uint32_t zoneID, uint32_t zoneInstance, uint32_t zoneClone, std::string serverIP, uint16_t serverPort) {
		auto* entity = Game::entityManager->GetEntity(objid);

		if (!entity) return;

		const auto sysAddr = entity->GetSystemAddress();

		if (serverIP.empty()) {
			ClientPackets::TransferToWorld::NoInstance(serverPort).Send(sysAddr);
			return;
		}

		auto* character = entity->GetCharacter();
		auto* characterComponent = entity->GetComponent<CharacterComponent>();

		if (character && characterComponent) {
			character->SetZoneID(zoneID);
			character->SetZoneInstance(zoneInstance);
			character->SetZoneClone(zoneClone);

			characterComponent->SetLastRocketConfig(u"");
			characterComponent->AddVisitedLevel(LWOZONEID(zoneID, LWOINSTANCEID_INVALID, zoneClone));

			character->SaveXMLToDatabase();
		}

		ClientPackets::TransferToWorld transfer;
		transfer.serverIP = LUString(serverIP);
		transfer.serverPort = serverPort;
		transfer.mythranShift = mythranShift;
		transfer.Send(sysAddr);

		Game::entityManager->DestructEntity(entity);
		});
}

const SystemAddress& CharacterComponent::GetSystemAddress() const {
	return m_SystemAddress;
}

void CharacterComponent::SetRespawnPos(const NiPoint3& position) {
	if (!m_Character) return;

	m_respawnPos = position;

	SetRespawnPoint(Game::zoneManager->GetZone()->GetWorldID(), position);

}

void CharacterComponent::SetRespawnRot(const NiQuaternion& rotation) {
	m_respawnRot = rotation;
}

void CharacterComponent::AddVisitedLevel(const LWOZONEID zoneID) {
	LWOZONEID toInsert(zoneID.GetMapID(), LWOINSTANCEID_INVALID, zoneID.GetCloneID());
	m_VisitedLevels.insert(toInsert);
}

void CharacterComponent::UpdateVisitedLevelsXml(tinyxml2::XMLElement& vl) {
	vl.DeleteChildren();
	// <vl>
	for (const auto zoneID : m_VisitedLevels) {
		// <l id=\"1100\" cid=\"0\"/>
		auto* l = vl.InsertNewChildElement("l");
		l->SetAttribute("id", zoneID.GetMapID());
		l->SetAttribute("cid", zoneID.GetCloneID());
	}
	// </vl>
}

void CharacterComponent::LoadVisitedLevelsXml(const tinyxml2::XMLElement& vl) {
	// <vl>
	for (const auto* l = vl.FirstChildElement("l"); l != nullptr; l = l->NextSiblingElement("l")) {
		// <l id=\"1100\" cid=\"0\"/>
		LWOZONEID toInsert(l->IntAttribute("id"), LWOINSTANCEID_INVALID, l->IntAttribute("cid"));
		m_VisitedLevels.insert(toInsert);
	}
	// </vl>
}

void CharacterComponent::SetUScore(int64_t uscore, uint32_t source) {
	if (const auto* character = m_Parent->GetCharacter()) EconomyLedger::RecordUScore(character->GetID(), uscore - m_Uscore, source);
	m_Uscore = uscore;
}

void CharacterComponent::Allocator(Entity& entity, ObjectLoadState& state) {
	const auto characterID = state.GetComponentID(eReplicaComponentType::CHARACTER);
	if (characterID > 0 || entity.GetCharacter()) {
		// LWOCharacterComponent::Factory: possession control, mount control, pet creator, level
		// progression and forced movement, then the character, all componentID -1
		entity.AddComponent<PossessorComponent>(-1);
		entity.AddComponent<MountControlComponent>(-1);
		entity.AddComponent<PetCreatorComponent>(-1);
		entity.AddComponent<LevelProgressionComponent>(-1);
		entity.AddComponent<PlayerForcedMovementComponent>(-1);

		auto& systemAddress = entity.GetCharacter()->GetParentUser() ? entity.GetCharacter()->GetParentUser()->GetSystemAddress() : UNASSIGNED_SYSTEM_ADDRESS;
		entity.AddComponent<CharacterComponent>(-1, entity.GetCharacter(), systemAddress);

	}
}

void CharacterComponent::RegisterCoinDrop(const uint64_t count) {
	if (!m_Parent->IsPlayer()) return;

	m_DroppedCoins += count;
}

bool CharacterComponent::PickupCoins(const uint64_t count) {
	if (!m_Parent->IsPlayer()) return false;

	if (count > m_DroppedCoins) return false;

	m_DroppedCoins -= count;
	return true;
}

bool CharacterComponent::MsgPickupCurrency(GameMessages::PickupCurrencyEvent& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	const auto& pickup = event.msg;
	if (pickup.currency == 0) return true;

	auto* const character = m_Parent->GetCharacter();
	if (character && PickupCoins(pickup.currency)) {
		AddCoins(static_cast<int64_t>(pickup.currency), eLootSourceType::PICKUP, CoinSource::Position(pickup.position));
	}
	return true;
}

bool CharacterComponent::MsgSetTooltipFlag(GameMessages::NetGameMsgEvent<GameMessages::SetTooltipFlag>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	SetTooltipFlag(event.msg.iToolTip, event.msg.bFlag);
	return true;
}

bool CharacterComponent::MsgSetLastCustomBuild(GameMessages::NetGameMsgEvent<GameMessages::SetLastCustomBuild>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	SetLastCustomBuild(event.msg.tokenizedLOTList);
	return true;
}

bool CharacterComponent::MsgModifyPlayerZoneStatistic(GameMessages::NetGameMsgEvent<GameMessages::ModifyPlayerZoneStatistic>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	// Notify the character component that something's changed
	HandleZoneStatisticsUpdate(event.msg.zoneID, event.msg.statName, event.msg.statValue);
	return true;
}

bool CharacterComponent::MsgUpdatePlayerStatistic(GameMessages::NetGameMsgEvent<GameMessages::UpdatePlayerStatistic>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	UpdatePlayerStatistic(static_cast<StatisticID>(event.msg.updateID), static_cast<uint64_t>(std::max(event.msg.updateValue, static_cast<int64_t>(0))), event.IsFromClient());
	return true;
}

// The scripts that asked to hear of the player's celebrations ending
bool CharacterComponent::MsgCelebrationCompleted(GameMessages::NetGameMsgEvent<GameMessages::CelebrationCompleted>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	m_Parent->NotifyCelebrationCompleted();
	return true;
}

bool CharacterComponent::MsgSendActivitySummaryLeaderboardData(GameMessages::NetGameMsgEvent<GameMessages::SendActivitySummaryLeaderboardData>& event) {
	LOG("We got mail!");
	return true;
}

bool CharacterComponent::MsgParseChatMessage(GameMessages::NetGameMsgEvent<GameMessages::ParseChatMessage>& event) {
	// A chat command runs for the player that typed it
	if (!event.SenderIsTarget(m_Parent)) {
		LOG("Object %llu (LOT %i) is not the player that sent a chat command for it", m_Parent->GetObjectID(), m_Parent->GetLOT());
		return false;
	}
	const auto& chat = event.msg.wsString;
	if (!chat.empty() && chat[0] == L'/') {
		SlashCommandHandler::HandleChatCommand(chat, m_Parent, m_Parent->GetSystemAddress());
	}
	return true;
}

bool CharacterComponent::MsgReportBug(GameMessages::NetGameMsgEvent<GameMessages::ReportBug>& event) {
	// From the sender's character
	if (!event.SenderIsTarget(m_Parent) || !event.sender) return false;
	const auto& report = event.msg;

	IBugReports::Info reportInfo;
	// The body is stored narrowed to one byte per character, as DLU always did.
	for (const auto character : report.body) reportInfo.body.push_back(static_cast<char>(character));
	reportInfo.clientVersion = report.clientVersion;
	reportInfo.otherPlayer = report.otherPlayerID;
	reportInfo.selection = report.selection;

	auto* const reporter = event.sender;
	auto character = reporter->GetCharacter();
	if (character) reportInfo.characterId = character->GetID();

	// Report Abuse about another player sends their ID here (and "0" otherwise); that's a player report, not a bug
	if (const auto reportedId = GeneralUtils::TryParse<LWOOBJID>(reportInfo.otherPlayer).value_or(LWOOBJID_EMPTY); reportedId != LWOOBJID_EMPTY) {
		PlayerReports::ReportPlayer(reporter, reportedId, reportInfo.body);
		return true;
	}

	Database::Get()->InsertNewBugReport(reportInfo);
	DashboardNotify::Changed("bug_reports");
	return true;
}

bool CharacterComponent::MsgGetHotPropertyData(GameMessages::NetGameMsgEvent<GameMessages::GetHotPropertyData>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	SendHotProperties(event.IsFromClient() ? event.sysAddr : m_Parent->GetSystemAddress());
	return true;
}

void CharacterComponent::SendHotProperties(const SystemAddress& sysAddr) const {
	GameMessages::NewsSendHotPropertiesInfoToClient message;
	message.target = m_Parent->GetObjectID();
	const auto& hot = NewsHotProperties::Shared().Get();
	for (const auto index : HotPropertySlots::NewsOrder(hot.size())) message.properties.push_back(hot[index]);
	message.Send(sysAddr);
}

// Nothing is done with it
bool CharacterComponent::MsgVerifyAck(GameMessages::NetGameMsgEvent<GameMessages::VerifyAck>& event) {
	return true;
}

bool CharacterComponent::MsgModularAssemblyNIFCompleted(GameMessages::NetGameMsgEvent<GameMessages::ModularAssemblyNIFCompleted>& event) {
	return event.SenderIsTarget(m_Parent);
}

bool CharacterComponent::MsgBuildExitConfirmation(GameMessages::NetGameMsgEvent<GameMessages::BuildExitConfirmation>& event) {
	// Addressed to the thinking hat the player wears (the dispatcher hands it to the player), and naming the player
	if (!event.sender || event.sender != m_Parent) return false;
	if (event.msg.playerID != m_Parent->GetObjectID()) {
		LOG("Ignored BuildExitConfirmation from %llu for %llu", m_Parent->GetObjectID(), event.msg.playerID);
		return false;
	}

	// The mode itself was already ended by the messages before this one (BuildModeSet, PropertyEditorEnd,
	// DoneArrangingWithItem); live answered nothing here, so there is nothing more to do.
	LOG_DEBUG("Player %llu confirmed leaving build mode", event.msg.playerID);
	return true;
}

bool CharacterComponent::MsgPlayerLoaded(GameMessages::NetGameMsgEvent<GameMessages::PlayerLoaded>& event) {
	auto* const entity = m_Parent;
	const auto sysAddr = entity->GetSystemAddress();
	// A player reports that they themselves have loaded
	if (!entity->IsPlayer() || !event.SenderIsTarget(entity)) {
		LOG("Object %llu (LOT %i) is not the player that reported it as loaded", entity->GetObjectID(), entity->GetLOT());
		return false;
	}
	const auto* const zoneControlEntity = Game::entityManager->GetZoneControlEntity();
	// A client that kept its player across a seamless instance move is ready already; PlayerReady would only put
	// its camera's pitch back to the default (LWOCharacterComponent::iSendMessage)
	if (!WorldMigration::ArrivesSeamlessly(entity->GetObjectID())) {
		SendPlayerReady(zoneControlEntity);
	}
	entity->SetPlayerReadyForUpdates();

	// Venture vision from equipped items was sent before the client's UI existed on a fresh login
	if (auto* characterComponent = entity->GetComponent<CharacterComponent>()) characterComponent->ResendVentureVision();

	auto* ghostComponent = entity->GetComponent<GhostComponent>();
	if (ghostComponent != nullptr) {
		ghostComponent->ConstructLimboEntities();
	}

	InventoryComponent* inv = entity->GetComponent<InventoryComponent>();
	if (inv) {
		// Clear server-side skill state so AddItemSkills sends fresh AddSkill
		// packets to the now-ready client. Skills sent during entity construction
		// (Serialize) arrive before LWOSkillComponent is initialized and are dropped.
		inv->ClearSkills();
		auto items = inv->GetEquippedItems();
		for (auto pair : items) {
			const auto item = pair.second;

			inv->AddItemSkills(item.lot);
		}

		// Fixes a bug where testmapping too fast causes large item inventories to become invisible.
		// Only affects item inventory
		GameMessages::SetInventorySize setSize;
		setSize.target = entity->GetObjectID();
		setSize.inventoryType = eInventoryType::ITEMS;
		setSize.size = inv->GetInventory(eInventoryType::ITEMS)->GetSize();
		setSize.SendToClient(entity->GetSystemAddress());
	}

	GameMessages::RestoreToPostLoadStats restoreStats;
	restoreStats.target = entity->GetObjectID();
	restoreStats.SendToClient(sysAddr);

	auto* const destroyable = entity->GetComponent<DestroyableComponent>();
	if (destroyable) destroyable->SetImagination(destroyable->GetImagination());
	Game::entityManager->SerializeEntity(entity);

	for (auto* const race : RacingControlComponent::All()) race->OnPlayerLoaded(entity);

	Entity* zoneControl = Game::entityManager->GetZoneControlEntity();
	// The scripts hear of it as a server send naming the player that loaded (never re-handled by a component)
	GameMessages::NetGameMsgEvent<GameMessages::PlayerLoaded> loaded;
	loaded.msg.target = entity->GetObjectID();
	loaded.msg.playerID = entity->GetObjectID();
	loaded.target = entity->GetObjectID();
	loaded.sender = entity;
	if (zoneControl) {
		// The minigame's teams as they are, before the zone script can change them
		if (auto* const minigame = zoneControl->GetComponent<MiniGameControlComponent>()) minigame->OnPlayerLoaded(entity->GetSystemAddress());
		ScriptComponent::Forward(*zoneControl, loaded);
	}

	std::vector<Entity*> scriptedActs = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::SCRIPT);
	for (Entity* scriptEntity : scriptedActs) {
		if (!zoneControl || scriptEntity->GetObjectID() != zoneControl->GetObjectID()) { // Don't want to trigger twice on instance worlds
			ScriptComponent::Forward(*scriptEntity, loaded);
		}
	}

	// In an activity's world: onto its local team, once the zone's scripts have set the player up (live)
	if (auto* const teams = entity->GetComponent<TeamsComponent>()) teams->OnPlayerLoaded();

	//Kill player if health == 0
	if (entity->GetIsDead()) {
		entity->Smash(entity->GetObjectID());
	}

	//if the player has moved significantly, move them back:
	if ((entity->GetPosition().y - entity->GetCharacter()->GetOriginalPos().y) > 2.0f) {
		// Disabled until fixed
		//GameMessages::Teleport(entity->GetObjectID(), entity->GetCharacter()->GetOriginalPos(), entity->GetCharacter()->GetOriginalRot(), true).Send(entity->GetSystemAddress());
	}

	// The finish line flag of a player who finished its mission, then the GM-only items of a player who is no GM
	if (auto* const flags = entity->GetComponent<FlagComponent>()) flags->OnPlayerLoaded();
	if (auto* const inventory = entity->GetComponent<InventoryComponent>()) inventory->RemoveGMItemsUnlessGM();

	// A jetpack that is worn works again in the new world (jetpack mode is not saved)
	if (auto* const inventory = entity->GetComponent<InventoryComponent>()) inventory->RecastEquippedJetPacks();

	// Moved here from another instance: put back what their save doesn't keep (the pet that was out)
	WorldMigration::OnPlayerLoaded(entity);

	// A brick by brick build that ended without a save (disconnect, crash): rebuild the autosave or give back the
	// models that were open
	if (auto* const bbb = entity->GetComponent<BBBComponent>()) bbb->OnPlayerLoaded();

	// On a property: whether they are a best friend of the owner, who may build (and the owner arriving lets them)
	if (auto* property = PropertyManagementComponent::Instance()) property->OnPlayerLoaded(*entity);

	LOG("Player %s (%llu) loaded.", entity->GetCharacter()->GetName().c_str(), entity->GetObjectID());

	// After we've done our thing, tell the client they're ready
	GameMessages::PlayerReady zoneReady;
	zoneReady.target = Game::zoneManager->GetZoneControlObject()->GetObjectID();
	zoneReady.SendToClient(sysAddr);

	if (Game::config->GetValue("allow_players_to_skip_cinematics") != "1"
		|| !entity->GetComponent<FlagComponent>()
		|| !entity->GetComponent<FlagComponent>()->GetFlag(ePlayerFlag::DLU_SKIP_CINEMATICS)) return true;
	entity->AddCallbackTimer(0.5f, [entity, sysAddr]() {
		if (!entity) return;
		GameMessages::EndCinematic endCinematic;
		endCinematic.target = entity->GetObjectID();
		endCinematic.Send(sysAddr);
		});
	return true;
}

bool CharacterComponent::MsgRequestUse(GameMessages::NetGameMsgEvent<GameMessages::RequestUse>& event) {
	// Only a client's RequestUse is handled here: the use delivered to the used object (a RequestUseEvent) is for its components
	if (!event.IsFromClient() || !event.SenderIsTarget(m_Parent)) {
		if (event.IsFromClient()) LOG_DEBUG("RequestUse of (%llu) for (%llu): not the sender's own player", event.msg.object, m_Parent->GetObjectID());
		return false;
	}
	Entity* interactedObject = Game::entityManager->GetEntity(event.msg.object);

	if (interactedObject == nullptr) {
		LOG("Object %llu tried to interact, but doesn't exist!", event.msg.object);

		return true;
	}

	if (interactedObject->GetLOT() == 9524) {
		if (auto* const editor = m_Parent->GetComponent<PropertyEditorComponent>()) editor->SetBuildMode(true);
	}

	// The used object's script may refuse the use
	GameMessages::CheckUseRequirements check;
	check.target = interactedObject->GetObjectID();
	check.objIDUser = m_Parent->GetObjectID();
	check.objIDObjectForUse = interactedObject->GetObjectID();
	interactedObject->HandleMsg(check);
	if (!check.bCanUse) {
		LOG_DEBUG("RequestUse of (%llu) LOT %i by (%llu): its script refused it", interactedObject->GetObjectID(), interactedObject->GetLOT(), m_Parent->GetObjectID());
		return true;
	}

	interactedObject->RequestUse(event.msg, *m_Parent);

	//Perform use task if possible:
	auto missionComponent = m_Parent->GetComponent<MissionComponent>();

	if (!missionComponent) return true;

	missionComponent->Progress(eMissionTaskType::TALK_TO_NPC, interactedObject->GetLOT(), interactedObject->GetObjectID());
	missionComponent->Progress(eMissionTaskType::INTERACT, interactedObject->GetLOT(), interactedObject->GetObjectID());
	return true;
}

bool CharacterComponent::MsgMatchRequest(GameMessages::NetGameMsgEvent<GameMessages::MatchRequest>& event) {
	// A player asks for their own match
	if (!event.SenderIsTarget(m_Parent)) {
		LOG("Object %llu (LOT %i) is not the player that sent a match request for it", m_Parent->GetObjectID(), m_Parent->GetLOT());
		return false;
	}
	const auto& msg = event.msg;
	std::vector<Entity*> scriptedActs = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::SCRIPTED_ACTIVITY);
	if (msg.type == 0) { // join
		if (msg.value != 0) {
			for (Entity* scriptedAct : scriptedActs) {
				auto* comp = scriptedAct->GetComponent<ScriptedActivityComponent>();
				if (!comp) continue;
				if (comp->GetActivityID() == msg.value) {
					comp->MatchJoin(m_Parent, msg.playerChoices, msg.activator);
				}
			}
		}
	} else if (msg.type == 1) { // ready/unready
		// Answered like a join (live), then the chat server tells the lobby (docs/Matchmaking.md)
		GameMessages::MatchResponse response;
		response.target = m_Parent->GetObjectID();
		response.response = 0;
		response.SendToClient(m_Parent->GetSystemAddress());
		ActivityComponent::PlayerReady(m_Parent, msg.value != 0);
	}
	return true;
}

bool CharacterComponent::MsgRequestActivitySummaryLeaderboardData(GameMessages::NetGameMsgEvent<GameMessages::RequestActivitySummaryLeaderboardData>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	// The client won't accept more than 10 results even if we wanted it to
	LeaderboardManager::SendLeaderboard(event.msg.gameID, static_cast<Leaderboard::InfoType>(event.msg.queryType), event.msg.weekly, m_Parent->GetObjectID(), m_Parent->GetObjectID(), 10);
	return true;
}

bool CharacterComponent::MsgActivityStateChangeRequest(GameMessages::NetGameMsgEvent<GameMessages::ActivityStateChangeRequest>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	const auto& msg = event.msg;
	auto* assosiate = Game::entityManager->GetEntity(msg.objectID);

	LOG("%s [%i, %i] from %i to %i", GeneralUtils::UTF16ToWTF8(msg.stringValue).c_str(), msg.value1, msg.value2, m_Parent->GetLOT(), assosiate != nullptr ? assosiate->GetLOT() : 0);

	// The shooting galleries' scripts hear of it first (a server send to each), then the player's own script (its
	// ScriptComponent, registered after this component)
	std::vector<Entity*> scriptedActs = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::SHOOTING_GALLERY);
	for (Entity* scriptEntity : scriptedActs) {
		GameMessages::NetGameMsgEvent<GameMessages::ActivityStateChangeRequest> forward(msg);
		scriptEntity->HandleMsg(forward);
	}
	return true;
}

bool CharacterComponent::MsgCinematicUpdate(GameMessages::NetGameMsgEvent<GameMessages::CinematicUpdate>& event) {
	// Only a client's: what this passes on to the scripts (this player's too) is a server send
	if (!event.IsFromClient() || !event.SenderIsTarget(m_Parent)) return false;
	const auto& msg = event.msg;
	// Every scripted object's script hears of it with the player (a server send to each, naming the player)
	std::vector<Entity*> scriptedActs = Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::SCRIPT);
	for (Entity* scriptEntity : scriptedActs) {
		GameMessages::NetGameMsgEvent<GameMessages::CinematicUpdate> forward(msg);
		forward.sender = m_Parent;
		scriptEntity->HandleMsg(forward);
	}
	return true;
}


bool CharacterComponent::MsgConfirmDonationOnPlayer(GameMessages::NetGameMsgEvent<GameMessages::ConfirmDonationOnPlayer>& event) {
	if (!event.SenderIsTarget(m_Parent) || !m_CurrentInteracting) return false;

	// The vendor is the one the player is using; the message's vendorID is not read
	auto* const donationEntity = Game::entityManager->GetEntity(m_CurrentInteracting);
	if (!donationEntity) return false;
	auto* const donationVendorComponent = donationEntity->GetComponent<DonationVendorComponent>();
	if (!donationVendorComponent) return false;
	donationVendorComponent->ConfirmDonation(*m_Parent);
	return true;
}

bool CharacterComponent::MsgCancelDonationOnPlayer(GameMessages::NetGameMsgEvent<GameMessages::CancelDonationOnPlayer>& event) {
	if (!event.SenderIsTarget(m_Parent)) return false;
	auto* const inventoryComponent = m_Parent->GetComponent<InventoryComponent>();
	if (!inventoryComponent) return false;
	auto* const inventory = inventoryComponent->GetInventory(eInventoryType::DONATION);
	if (!inventory) return false;
	auto items = inventory->GetItems();
	for (auto& [itemID, item] : items) {
		inventoryComponent->MoveItemToInventory(item, eInventoryType::BRICKS, item->GetCount(), false, false, true);
	}
	m_CurrentInteracting = LWOOBJID_EMPTY;
	return true;
}

bool CharacterComponent::MsgGetFactionTokenType(GameMessages::GetFactionTokenType& tokenMsg) {
	GameMessages::GetFlag getFlagMsg{};

	getFlagMsg.flagID = ePlayerFlag::ASSEMBLY_FACTION;
	m_Parent->HandleMsg(getFlagMsg);
	if (getFlagMsg.flag) tokenMsg.tokenType = 8318;

	getFlagMsg.flagID = ePlayerFlag::SENTINEL_FACTION;
	m_Parent->HandleMsg(getFlagMsg);
	if (getFlagMsg.flag) tokenMsg.tokenType = 8319;

	getFlagMsg.flagID = ePlayerFlag::PARADOX_FACTION;
	m_Parent->HandleMsg(getFlagMsg);
	if (getFlagMsg.flag) tokenMsg.tokenType = 8320;

	getFlagMsg.flagID = ePlayerFlag::VENTURE_FACTION;
	m_Parent->HandleMsg(getFlagMsg);
	if (getFlagMsg.flag) tokenMsg.tokenType = 8321;

	LOG("Returning token type %i", tokenMsg.tokenType);
	return tokenMsg.tokenType != LOT_NULL;
}

CoinSource CoinSource::Object(const Entity& source) {
	CoinSource coinSource;
	coinSource.object = source.GetObjectID();
	coinSource.lot = source.GetLOT();
	return coinSource;
}

CoinSource CoinSource::Position(const NiPoint3& position) {
	CoinSource coinSource;
	coinSource.position = position;
	return coinSource;
}

CoinSource CoinSource::Trade(const LWOOBJID tradeID) {
	CoinSource coinSource;
	coinSource.tradeID = tradeID;
	return coinSource;
}

GameMessages::SetCurrency CharacterComponent::MakeSetCurrency(const LWOOBJID player, const int64_t coins, const eLootSourceType coinSource, const CoinSource& source) {
	GameMessages::SetCurrency setCurrency;
	setCurrency.target = player;
	setCurrency.currency = coins;
	setCurrency.position = source.position;
	setCurrency.sourceLOT = source.lot;
	setCurrency.sourceID = source.object;
	setCurrency.sourceTradeID = source.tradeID;
	setCurrency.sourceType = coinSource;
	return setCurrency;
}

void CharacterComponent::AddCoins(const int64_t coins, const eLootSourceType coinSource, const CoinSource& source) {
	int64_t sum{};
	if (__builtin_add_overflow(m_Coins, coins, &sum)) sum = coins > 0 ? std::numeric_limits<int64_t>::max() : 0;
	SetCoins(sum, coinSource, source);
}

void CharacterComponent::SetCoins(int64_t coins, const eLootSourceType coinSource, const CoinSource& source) {
	if (coins < 0) coins = 0;
	// What does not fit is lost; live still told the client the coins asked for (a wallet at its most that picked
	// up 1 coin was sent its most plus 1), and the client stops them at the most too
	const auto kept = std::max<int64_t>(0, std::min(coins, m_MaxCoins));

	EconomyLedger::RecordCoins(m_Character ? m_Character->GetID() : LWOOBJID_EMPTY, kept - m_Coins, coinSource);
	const auto gained = kept > m_Coins ? static_cast<uint64_t>(kept - m_Coins) : 0;
	m_Coins = kept;

	MakeSetCurrency(m_Parent->GetObjectID(), coins, coinSource, source).SendToClient(m_Parent->GetSystemAddress());

	// Live followed every coin gain with CurrencyCollected (the amount gained); losses had none
	if (gained > 0) UpdatePlayerStatistic(CurrencyCollected, gained);
}

bool CharacterComponent::MsgDie(GameMessages::NetGameMsgEvent<GameMessages::Die>& event) {
	UpdatePlayerStatistic(TimesSmashed);
	return false;
}

void CharacterComponent::Preshutdown() {
	if (!m_Parent->IsPlayer()) return;
	std::vector<Entity*> listeners;
	const auto add = [&listeners](Entity* const listener) {
		if (listener && std::ranges::find(listeners, listener) == listeners.end()) listeners.push_back(listener);
	};
	if (auto* const property = PropertyManagementComponent::Instance()) add(property->GetParent());
	add(Game::entityManager->GetZoneControlEntity());
	for (const auto type : { eReplicaComponentType::SCRIPTED_ACTIVITY, eReplicaComponentType::BUILD_BORDER, eReplicaComponentType::QUICK_BUILD }) {
		for (auto* const listener : Game::entityManager->GetEntitiesByComponent(type)) add(listener);
	}

	GameMessages::PlayerExit playerExit;
	playerExit.player = m_Parent;
	for (auto* const listener : listeners) listener->HandleMsg(playerExit);
}

void CharacterComponent::ResetSmashChain() {
	m_ActiveSmashChain.reset();
	m_ActiveSmashChainLevel = 0;
	m_ActiveSmashChainProgress = 0.0f;
	m_ActiveSmashChainTime = 0.0f;
}

bool CharacterComponent::MsgSmashedObject(GameMessages::SmashedObject& msg) {
	bool onChain = false;
	if (m_ActiveSmashChain) {
		onChain = m_ActiveSmashChain->HasTarget(msg.templateID);
	} else {
		for (const auto& chain : CDClientManager::GetTable<CDSmashableChainTable>()->GetChains()) {
			if (chain.HasTarget(msg.templateID)) {
				onChain = true;
				ResetSmashChain();
				m_ActiveSmashChain = chain;
				break;
			}
		}
	}

	if (onChain) {
		const auto& level = m_ActiveSmashChain->levels[m_ActiveSmashChainLevel];
		// A level of 0 smashes fills at once (1 / 0 is infinite), as the client has it
		m_ActiveSmashChainProgress += 1.0f / static_cast<float>(level.smashCount);
		if (m_ActiveSmashChainProgress >= 1.0f) {
			if (m_ActiveSmashChainLevel + 1 < static_cast<int32_t>(CDSmashableChain::MAX_LEVELS)) {
				m_ActiveSmashChainLevel++;
				m_ActiveSmashChainProgress = 0.0f;
				m_ActiveSmashChainTime = 0.0f;
			} else if (!m_ActiveSmashChain->continuous) {
				onChain = false;
			}
		}
	}

	if (!onChain) ResetSmashChain();
	return true;
}

bool CharacterComponent::MsgCheckSmashchainOverride(GameMessages::CheckSmashchainOverride& msg) {
	if (!m_ActiveSmashChain) return false;
	const auto& level = m_ActiveSmashChain->levels[m_ActiveSmashChainLevel];
	msg.lootMatrixID = level.lootMatrixID;
	msg.rarityTableIndex = level.rarityTableIndex;
	msg.currencyIndex = level.currencyIndex;
	msg.currencyLevel = level.currencyLevel;
	return true;
}

void CharacterComponent::Run(const float deltaTime) {
	if (!m_ActiveSmashChain) return;
	const auto& level = m_ActiveSmashChain->levels[m_ActiveSmashChainLevel];
	if (level.timeLimit <= 0) return;
	m_ActiveSmashChainTime += deltaTime;
	if (m_ActiveSmashChainTime >= static_cast<float>(level.timeLimit)) ResetSmashChain();
}

bool CharacterComponent::MsgTransferToLastNonInstance(GameMessages::TransferToLastNonInstance& msg) {
	const auto* const character = m_Parent->GetCharacter();
	const auto zone = character ? character->GetLastNonInstanceZoneID() : 0;
	if (zone == 0) {
		LOG("Player %llu has no last non-instance zone to go to", m_Parent->GetObjectID());
		return true;
	}
	SendToZone(zone);
	return true;
}

bool CharacterComponent::MsgGetCurrency(GameMessages::GetCurrency& msg) {
	msg.currency = GetCoins();
	return true;
}

void CharacterComponent::SetHeadspacePicker(const LWOOBJID source, std::vector<LWOMAPID> maps) {
	m_HeadspacePickerSource = source;
	m_HeadspacePickerMaps = std::move(maps);
}

bool CharacterComponent::MsgMessageBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>& event) {
	if (!HeadspacePicker::IsAnswer(event.msg) || !event.SenderIsTarget(m_Parent)) return false;
	if (m_HeadspacePickerSource == LWOOBJID_EMPTY) return false;

	const auto source = std::exchange(m_HeadspacePickerSource, LWOOBJID_EMPTY);
	const auto offered = std::exchange(m_HeadspacePickerMaps, {});
	HeadspacePicker::Answer(*m_Parent, source, HeadspacePicker::ChosenMap(event.msg, offered));
	return true;
}

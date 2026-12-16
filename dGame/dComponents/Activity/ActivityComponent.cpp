#include "ActivityComponent.h"
#include "ScriptedActivityComponent.h"
#include "EffectsMessages.h"
#include "GeneralUtils.h"
#include "ReceivedMsg.h"
#include "WorldPackets.h"
#include "ChatServerLink.h"
#include "ChatPackets.h"
#include "GameMessages.h"
#include "ActivityMessages.h"
#include "ScriptMessages.h"
#include "CDClientManager.h"
#include "MissionComponent.h"
#include "Character.h"
#include "dZoneManager.h"
#include "Game.h"
#include "Logger.h"
#include "ClientPackets.h"
#include "EntityManager.h"
#include "ChatPackets.h"
#include "BitStreamUtils.h"
#include "dServer.h"
#include "GeneralUtils.h"
#include "dZoneManager.h"
#include "dConfig.h"
#include "InventoryComponent.h"
#include "DestroyableComponent.h"
#include "Loot.h"
#include "eMissionTaskType.h"
#include "eMatchUpdate.h"
#include "ServiceType.h"
#include "MessageType/Chat.h"

#include "CDActivityRewardsTable.h"
#include "CDComponentsRegistryTable.h"
#include "CDObjectsTable.h"
#include "CDClientDatabase.h"
#include "CDActivitiesTable.h"
#include "LeaderboardManager.h"
#include "CharacterComponent.h"
#include "Amf3.h"
#include <ranges>

namespace {
	const ActivityInstance g_EmptyInstance{ nullptr, CDActivities{} };
}

ActivityComponent::ActivityComponent(Entity* parent, int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&ActivityComponent::OnGetObjectReportInfo);
	RegisterMsg(&ActivityComponent::MsgAddActivityUser);
	RegisterMsg(&ActivityComponent::MsgRemoveActivityUser);
	RegisterMsg(&ActivityComponent::MsgActivityUserExists);
	RegisterMsg(&ActivityComponent::MsgGetActivityUser);
	RegisterMsg(&ActivityComponent::MsgGetAllActivityUsers);
	RegisterMsg(&ActivityComponent::MsgGetNumActivityUsers);
	RegisterMsg(&ActivityComponent::MsgCompleteActivity);
	RegisterMsg(&ActivityComponent::MsgSetActivityUserData);
	RegisterMsg(&ActivityComponent::MsgGetActivityUserData);
	RegisterMsg(&ActivityComponent::MsgGetActivityID);
	RegisterMsg(&ActivityComponent::MsgDistributeActivityRewards);
	RegisterMsg(&ActivityComponent::MsgGetActivityReward);
	RegisterMsg(&ActivityComponent::MsgActivityTimerSet);
	RegisterMsg(&ActivityComponent::MsgActivityTimerGet);
	RegisterMsg(&ActivityComponent::MsgActivityTimerStop);
	RegisterMsg(&ActivityComponent::MsgActivityTimerStopAllTimers);
	RegisterMsg(&ActivityComponent::MsgActivityTimerReset);
	RegisterMsg(&ActivityComponent::MsgActivityTimerModify);
	RegisterMsg(&ActivityComponent::MsgChargeActivityCost);
	RegisterMsg(&ActivityComponent::MsgSetActivityParams);
	RegisterMsg(&ActivityComponent::MsgRequestActivityEnter);
	RegisterMsg(&ActivityComponent::MsgUpdateActivityLeaderboard);
}

/*
* This is precisely what the client does functionally
* Use the component id as the default activity id and load its data from the database
* if activityID is specified and if that column exists in the activities table, update the activity info with that data.
*/
void ActivityComponent::LoadDataFromTemplate() {
	m_ActivityID = m_ComponentID;
	LoadActivityData(m_ComponentID);
}

// The level config's activityID, when there, replaces it
void ActivityComponent::LoadConfigData() {
	if (m_Parent->HasVar(u"activityID")) {
		m_ActivityID = m_Parent->GetVar<int32_t>(u"activityID");
		LoadActivityData(m_ActivityID);
	}
}
void ActivityComponent::LoadActivityData(const int32_t activityId) {
	CDActivitiesTable* activitiesTable = CDClientManager::GetTable<CDActivitiesTable>();
	std::vector<CDActivities> activities = activitiesTable->Query([activityId](CDActivities entry) {return (entry.ActivityID == activityId); });

	bool soloRacing = Game::config->GetValue("solo_racing") == "1";
	for (CDActivities activity : activities) {
		m_ActivityInfo = activity;
		if (static_cast<Leaderboard::Type>(activity.leaderboardType) == Leaderboard::Type::Racing && soloRacing) {
			m_ActivityInfo.minTeamSize = 1;
			m_ActivityInfo.minTeams = 1;
		}
		if (m_ActivityInfo.instanceMapID == -1) {
			const auto& transferOverride = m_Parent->GetVarAsString(u"transferZoneID");
			if (!transferOverride.empty()) {
				m_ActivityInfo.instanceMapID =
					GeneralUtils::TryParse<uint32_t>(transferOverride).value_or(m_ActivityInfo.instanceMapID);
			}
		}
	}
}

void ActivityComponent::Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) {
	// A construction always carries the players: it is the only way a client coming into range learns who is in the
	// activity (LWOActivityComponent::Deserialize), and live wrote the block, empty or not, on every one
	const bool writeActivityInfo = m_DirtyActivityInfo || bIsInitialUpdate;
	outBitStream.Write(writeActivityInfo);
	if (writeActivityInfo) {
		WriteActivityPlayers(outBitStream);
		if (!bIsInitialUpdate) m_DirtyActivityInfo = false;
	}
}

void ActivityComponent::WriteActivityPlayers(RakNet::BitStream& outBitStream) const {
	outBitStream.Write<uint32_t>(m_ActivityPlayers.size());
	for (const auto& [playerID, values] : m_ActivityPlayers) {
		outBitStream.Write<LWOOBJID>(playerID);
		for (const auto& activityValue : values) {
			outBitStream.Write<float_t>(activityValue);
		}
	}
}

void ActivityComponent::AddActivityPlayerData(const LWOOBJID playerID) {
	if (!m_ActivityPlayers.try_emplace(playerID).second) return;
	m_RolledRewards.erase(playerID);
	m_DirtyActivityInfo = true;
}

void ActivityComponent::ReloadConfig() {
	CDActivitiesTable* activitiesTable = CDClientManager::GetTable<CDActivitiesTable>();
	std::vector<CDActivities> activities = activitiesTable->Query([this](CDActivities entry) {return (entry.ActivityID == m_ActivityID); });
	for (auto activity : activities) {
		auto mapID = m_ActivityInfo.instanceMapID;
		if (static_cast<Leaderboard::Type>(activity.leaderboardType) == Leaderboard::Type::Racing && Game::config->GetValue("solo_racing") == "1") {
			m_ActivityInfo.minTeamSize = 1;
			m_ActivityInfo.minTeams = 1;
		} else {
			m_ActivityInfo.minTeamSize = activity.minTeamSize;
			m_ActivityInfo.minTeams = activity.minTeams;
		}
	}
}

void ActivityComponent::HandleMessageBoxResponse(Entity* player, const std::string& id) {
	if (id == "LobbyExit") {
		PlayerLeave(player->GetObjectID());
	} else if (id == "PlayButton") {
		PlayerJoin(player);
	}
}

void ActivityComponent::PlayerJoin(Entity* player, const std::string& playerChoices) {
	// If we have a lobby, queue the player and allow others to join, otherwise spin up an instance on the spot
	if (HasLobby()) {
		PlayerJoinLobby(player, playerChoices);
	} else if (!IsPlayedBy(player)) {
		NewInstance().AddParticipant(player);
	}
}

void ActivityComponent::MatchJoin(Entity* player, const std::string& playerChoices, const LWOOBJID activator) {
	m_MatchingValues.erase(player->GetObjectID());
	if (activator == LWOOBJID_EMPTY) {
		PlayerJoin(player, playerChoices);
		return;
	}
	GameMessages::MatchGetDataForPlayer data;
	data.target = activator;
	data.player = player->GetObjectID();
	data.activityID = GetActivityID();
	for (const auto& line : GeneralUtils::SplitString(playerChoices, '\n')) {
		if (line.empty()) continue;
		LwoNameValue::LDFPtr choice(LDFBaseData::DataFromString(line));
		if (choice) data.playerChoices.values.insert_or_assign(choice->GetKey(), std::move(choice));
	}
	auto* const activatorEntity = Game::entityManager->GetEntity(activator);
	// Someone has to approve the choices: no answer is a refusal too
	if (!activatorEntity || !activatorEntity->HandleMsg(data) || !data.bOK) {
		LOG("Player %llu's match choices for activity %i were refused (activator %llu)", player->GetObjectID(), GetActivityID(), activator);
		GameMessages::MatchResponse response;
		response.target = player->GetObjectID();
		response.response = MATCH_RESPONSE_REFUSED;
		response.SendToClient(player->GetSystemAddress());
		return;
	}
	if (!data.finalValues.values.empty()) m_MatchingValues.insert_or_assign(player->GetObjectID(), data.finalValues);
	PlayerJoin(player, playerChoices);
}

namespace {
	void SendMatchRequest(const LWOOBJID playerID, const ChatPackets::eMatchRequestType type, const int32_t value) {
		ChatPackets::MatchRequest request;
		request.playerID = playerID;
		request.type = type;
		request.value = value;
		ChatServerLink::Send(request);
	}
}

void ActivityComponent::PlayerJoinLobby(Entity* player, const std::string& playerChoices) {
	if (!m_Parent->HasComponent(eReplicaComponentType::QUICK_BUILD)) {
		GameMessages::MatchResponse matchResponse;
		matchResponse.target = player->GetObjectID();
		matchResponse.response = 0;
		matchResponse.SendToClient(player->GetSystemAddress()); // tell the client they joined a lobby
	}

	auto* character = player->GetCharacter();
	if (character != nullptr)
		character->SetLastNonInstanceZoneID(Game::zoneManager->GetZone()->GetWorldID());

	// The lobbies are the chat server's, so players of every instance of this zone wait together (docs/Matchmaking.md).
	// It gets what this world read from the activity, overrides (solo racing, transfer zone) included.
	ChatPackets::MatchRequest request;
	request.playerID = player->GetObjectID();
	request.type = ChatPackets::eMatchRequestType::JOIN;
	request.activityID = m_ActivityInfo.ActivityID;
	request.playerName = character != nullptr ? character->GetName() : "";
	request.playerChoices = playerChoices;
	request.instanceMapID = m_ActivityInfo.instanceMapID;
	request.minTeams = m_ActivityInfo.minTeams;
	request.maxTeams = m_ActivityInfo.maxTeams;
	request.minTeamSize = m_ActivityInfo.minTeamSize;
	request.maxTeamSize = m_ActivityInfo.maxTeamSize;
	request.waitTime = m_ActivityInfo.waitTime;
	request.startDelay = m_ActivityInfo.startDelay;
	ChatServerLink::Send(request);
}

void ActivityComponent::PlayerLeave(LWOOBJID playerID) {
	// Not applicable for non-lobby instances
	if (!HasLobby()) return;
	m_MatchingValues.erase(playerID);
	SendMatchRequest(playerID, ChatPackets::eMatchRequestType::LEAVE, 0);
}

void ActivityComponent::StartMatch(const ChatPackets::MatchTransfer& transfer) {
	auto& instance = NewInstance();
	for (const auto playerID : transfer.players) {
		auto* const entity = Game::entityManager->GetEntity(playerID);
		if (entity == nullptr || !CheckCost(entity)) {
			continue;
		}

		instance.AddParticipant(entity);
		// What the activity's script kept for the match's map goes with the player
		const auto matching = m_MatchingValues.find(playerID);
		if (matching != m_MatchingValues.end()) {
			if (auto* const character = entity->GetCharacter()) character->SetMatchingConfig(transfer.zoneID.GetMapID(), matching->second);
			m_MatchingValues.erase(matching);
		}
	}
	instance.TransferParticipants(transfer);
}

bool ActivityComponent::HasLobby() const {
	// If the player is not in the world he has to be, create a lobby for the transfer
	return m_ActivityInfo.instanceMapID != UINT_MAX && m_ActivityInfo.instanceMapID != Game::server->GetZoneID();
}

bool ActivityComponent::IsPlayedBy(Entity* player) const {
	for (const auto& instance : m_Instances) {
		for (const auto* instancePlayer : instance.GetParticipants()) {
			if (instancePlayer != nullptr && instancePlayer->GetObjectID() == player->GetObjectID())
				return true;
		}
	}

	return false;
}

bool ActivityComponent::IsPlayedBy(LWOOBJID playerID) const {
	for (const auto& instance : m_Instances) {
		for (const auto* instancePlayer : instance.GetParticipants()) {
			if (instancePlayer != nullptr && instancePlayer->GetObjectID() == playerID)
				return true;
		}
	}

	return false;
}

bool ActivityComponent::CheckCost(Entity* player) const {
	if (m_ActivityInfo.optionalCostLOT <= 0 || m_ActivityInfo.optionalCostCount <= 0)
		return true;

	auto* inventoryComponent = player->GetComponent<InventoryComponent>();
	if (inventoryComponent == nullptr)
		return false;

	if (inventoryComponent->GetLotCount(m_ActivityInfo.optionalCostLOT) < m_ActivityInfo.optionalCostCount)
		return false;

	return true;
}

bool ActivityComponent::TakeCost(Entity* player) const {
	if (!CheckCost(player)) return false;
	// An activity without a cost (its cost columns empty, read as -1) has nothing to take
	if (m_ActivityInfo.optionalCostLOT <= 0 || m_ActivityInfo.optionalCostCount <= 0) return true;
	auto* inventoryComponent = player->GetComponent<InventoryComponent>();
	return inventoryComponent && inventoryComponent->RemoveItem(m_ActivityInfo.optionalCostLOT, m_ActivityInfo.optionalCostCount, eInventoryType::ALL);
}

void ActivityComponent::PlayerReady(Entity* player, bool bReady) {
	SendMatchRequest(player->GetObjectID(), ChatPackets::eMatchRequestType::READY, bReady ? 1 : 0);
}

ActivityInstance& ActivityComponent::NewInstance() {
	m_Instances.push_back(ActivityInstance(m_Parent, m_ActivityInfo));
	return m_Instances.back();
}

const ActivityInstance& ActivityComponent::GetInstance(const LWOOBJID playerID) const {
	for (const auto& instance : m_Instances) {
		for (const auto* participant : instance.GetParticipants()) {
			if (participant->GetObjectID() == playerID)
				return instance;
		}
	}

	return g_EmptyInstance;
}

bool ActivityComponent::PlayerHasActivityData(LWOOBJID playerID) const {
	return m_ActivityPlayers.contains(playerID);
}

void ActivityComponent::RemoveActivityPlayerData(LWOOBJID playerID) {
	m_ActivityPlayers.erase(playerID);
	m_RolledRewards.erase(playerID);
	m_DirtyActivityInfo = true;
}

float_t ActivityComponent::GetActivityValue(LWOOBJID playerID, uint32_t index) const {
	float value = -1.0f;

	const auto& data = m_ActivityPlayers.find(playerID);
	if (data != m_ActivityPlayers.cend()) {
		value = data->second[std::min(index, static_cast<uint32_t>(9))];
	}
	LOG_DEBUG("Player %llu has score %f at index %i", playerID, value, index);
	return value;
}

LWOOBJID ActivityComponent::GetActivityUser() const {
	return m_ActivityPlayers.empty() ? LWOOBJID_EMPTY : m_ActivityPlayers.begin()->first;
}

void ActivityComponent::SetActivityValue(LWOOBJID playerID, uint32_t index, float_t value) {
	auto& data = m_ActivityPlayers[playerID];
	data[std::min(index, static_cast<uint32_t>(9))] = value;
	LOG_DEBUG("%llu index %i has score of %f", playerID, index, value);
	m_DirtyActivityInfo = true;
	Game::entityManager->SerializeEntity(m_Parent);
}

void ActivityComponent::PlayerRemove(LWOOBJID playerID) {
	for (int i = 0; i < m_Instances.size(); i++) {
		auto& instance = m_Instances[i];
		auto participants = instance.GetParticipants();
		for (const auto* participant : participants) {
			if (participant != nullptr && participant->GetObjectID() == playerID) {
				instance.RemoveParticipant(participant);
				RemoveActivityPlayerData(playerID);

				// If the instance is empty after the delete of the participant, delete the instance too
				if (instance.GetParticipants().empty()) {
					m_Instances.erase(m_Instances.begin() + i);
				}
				return;
			}
		}
	}
}

void ActivityInstance::TransferParticipants(const ChatPackets::MatchTransfer& transfer) {
	const auto zoneID = transfer.zoneID.GetMapID();
	const auto zoneInstance = transfer.zoneID.GetInstanceID();
	const auto zoneClone = transfer.zoneID.GetCloneID();
	for (Entity* player : GetParticipants()) {
		// The match got no instance: the players stay, and each is told the map change failed
		if (transfer.serverIP.empty()) {
			ClientPackets::TransferToWorld::NoInstance(transfer.serverPort).Send(player->GetSystemAddress());
			continue;
		}

		LOG("Transferring %s to Zone %i (Instance %i | Clone %i | Mythran Shift: %s) with IP %s and Port %i", player->GetCharacter()->GetName().c_str(), zoneID, zoneInstance, zoneClone, transfer.mythranShift == true ? "true" : "false", transfer.serverIP.c_str(), transfer.serverPort);
		if (player->GetCharacter()) {
			auto* characterComponent = player->GetComponent<CharacterComponent>();
			if (characterComponent) {
				characterComponent->AddVisitedLevel(LWOZONEID(zoneID, LWOINSTANCEID_INVALID, zoneClone));
			}

			player->GetCharacter()->SetZoneID(zoneID);
			player->GetCharacter()->SetZoneInstance(zoneInstance);
			player->GetCharacter()->SetZoneClone(zoneClone);
		}

		ClientPackets::TransferToWorld transferToWorld;
		transferToWorld.serverIP = LUString(transfer.serverIP);
		transferToWorld.serverPort = transfer.serverPort;
		transferToWorld.mythranShift = transfer.mythranShift;
		transferToWorld.Send(player->GetSystemAddress());
	}

	m_NextZoneCloneID++;
}

void ActivityInstance::RewardParticipant(Entity* participant) {
	auto* missionComponent = participant->GetComponent<MissionComponent>();
	if (missionComponent) {
		missionComponent->Progress(eMissionTaskType::ACTIVITY, m_ActivityInfo.ActivityID);
	}

	// First, get the activity data
	auto* activityRewardsTable = CDClientManager::GetTable<CDActivityRewardsTable>();
	std::vector<CDActivityRewards> activityRewards = activityRewardsTable->Query([this](CDActivityRewards entry) { return (entry.objectTemplate == m_ActivityInfo.ActivityID); });

	if (!activityRewards.empty()) {
		const auto [minCoins, maxCoins] = Loot::GetActivityCoinRange(activityRewards[0]);

		Loot::DropLoot(participant, m_Parent->GetObjectID(), activityRewards[0].LootMatrixIndex, minCoins, maxCoins);
	}
}

std::vector<Entity*> ActivityInstance::GetParticipants() const {
	std::vector<Entity*> entities;
	entities.reserve(m_Participants.size());

	for (const auto& id : m_Participants) {
		auto* entity = Game::entityManager->GetEntity(id);
		if (entity != nullptr)
			entities.push_back(entity);
	}

	return entities;
}

void ActivityInstance::AddParticipant(Entity* participant) {
	const auto id = participant->GetObjectID();
	if (std::count(m_Participants.begin(), m_Participants.end(), id))
		return;

	m_Participants.push_back(id);
}

void ActivityInstance::RemoveParticipant(const Entity* participant) {
	const auto loadedParticipant = std::find(m_Participants.begin(), m_Participants.end(), participant->GetObjectID());
	if (loadedParticipant != m_Participants.end()) {
		m_Participants.erase(loadedParticipant);
	}
}

uint32_t ActivityInstance::GetScore() const {
	return score;
}

void ActivityInstance::SetScore(uint32_t score) {
	this->score = score;
}

bool ActivityComponent::OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo) {
	auto& activityInfo = reportInfo.info->PushDebug("Activity");

	auto& instances = activityInfo.PushDebug("Instances: " + std::to_string(m_Instances.size()));
	size_t i = 0;
	for (const auto& activityInstance : m_Instances) {
		auto& instance = instances.PushDebug("Instance " + std::to_string(i++));
		instance.PushDebug<AMFIntValue>("Score") = activityInstance.GetScore();
		instance.PushDebug<AMFIntValue>("Next Zone Clone ID") = activityInstance.GetNextZoneCloneID();

		{
			auto& activityInfo = instance.PushDebug("Activity Info");
			const auto& instanceActInfo = activityInstance.GetActivityInfo();
			activityInfo.PushDebug<AMFIntValue>("ActivityID") = instanceActInfo.ActivityID;
			activityInfo.PushDebug<AMFIntValue>("locStatus") = instanceActInfo.locStatus;
			activityInfo.PushDebug<AMFIntValue>("instanceMapID") = instanceActInfo.instanceMapID;
			activityInfo.PushDebug<AMFIntValue>("minTeams") = instanceActInfo.minTeams;
			activityInfo.PushDebug<AMFIntValue>("maxTeams") = instanceActInfo.maxTeams;
			activityInfo.PushDebug<AMFIntValue>("minTeamSize") = instanceActInfo.minTeamSize;
			activityInfo.PushDebug<AMFIntValue>("maxTeamSize") = instanceActInfo.maxTeamSize;
			activityInfo.PushDebug<AMFIntValue>("waitTime") = instanceActInfo.waitTime;
			activityInfo.PushDebug<AMFIntValue>("startDelay") = instanceActInfo.startDelay;
			activityInfo.PushDebug<AMFBoolValue>("requiresUniqueData") = instanceActInfo.requiresUniqueData;
			activityInfo.PushDebug<AMFIntValue>("leaderboardType") = instanceActInfo.leaderboardType;
			activityInfo.PushDebug<AMFBoolValue>("localize") = instanceActInfo.localize;
			activityInfo.PushDebug<AMFIntValue>("optionalCostLOT") = instanceActInfo.optionalCostLOT;
			activityInfo.PushDebug<AMFIntValue>("optionalCostCount") = instanceActInfo.optionalCostCount;
			activityInfo.PushDebug<AMFBoolValue>("showUIRewards") = instanceActInfo.showUIRewards;
			activityInfo.PushDebug<AMFIntValue>("CommunityActivityFlagID") = instanceActInfo.CommunityActivityFlagID;
			activityInfo.PushDebug<AMFStringValue>("gate_version") = instanceActInfo.gate_version;
			activityInfo.PushDebug<AMFBoolValue>("noTeamLootOnDeath") = instanceActInfo.noTeamLootOnDeath;
			activityInfo.PushDebug<AMFDoubleValue>("optionalPercentage") = instanceActInfo.optionalPercentage;
		}

		auto& participants = instance.PushDebug("Participants");
		for (const auto* participant : activityInstance.GetParticipants()) {
			if (!participant) continue;
			auto* character = participant->GetCharacter();
			if (!character) continue;
			participants.PushDebug<AMFStringValue>(std::to_string(participant->GetObjectID()) + ": " + character->GetName()) = "";
		}
	}

	auto& activityPlayers = activityInfo.PushDebug("Activity Players");
	for (const auto& [playerID, playerScores] : m_ActivityPlayers) {
		auto* const activityPlayerEntity = Game::entityManager->GetEntity(playerID);
		if (!activityPlayerEntity) continue;
		auto* character = activityPlayerEntity->GetCharacter();
		if (!character) continue;

		auto& playerData = activityPlayers.PushDebug(std::to_string(playerID) + " " + character->GetName());

		auto& scores = playerData.PushDebug("Scores");
		for (size_t i = 0; i < 10; ++i) {
			scores.PushDebug<AMFDoubleValue>(std::to_string(i)) = playerScores[i];
		}
	}

	activityInfo.PushDebug<AMFIntValue>("ActivityID") = m_ActivityID;
	return true;
}

ScriptedActivityComponent::ScriptedActivityComponent(Entity* parent, const int32_t componentID) : ActivityComponent(parent, componentID) {
	RegisterMsg(&ScriptedActivityComponent::MsgMessageBoxRespond);
}

bool ScriptedActivityComponent::MsgMessageBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>& event) {
	auto* const user = GameMessages::BoxAnswerer(event, m_Parent);
	if (!user) return false;

	HandleMessageBoxResponse(user, GeneralUtils::UTF16ToWTF8(event.msg.identifier));
	return true;
}


bool ActivityComponent::MsgAddActivityUser(GameMessages::AddActivityUser& msg) {
	if (msg.userID == LWOOBJID_EMPTY || m_ActivityPlayers.contains(msg.userID)) return true;
	const auto capacity = m_MaxUsers >= 0 ? static_cast<uint32_t>(m_MaxUsers) : m_ActivityInfo.maxTeams * m_ActivityInfo.maxTeamSize;
	if ((capacity > 0 || m_MaxUsers == 0) && m_ActivityPlayers.size() >= capacity) return true;
	AddActivityPlayerData(msg.userID);
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool ActivityComponent::MsgRemoveActivityUser(GameMessages::RemoveActivityUser& msg) {
	if (msg.userID != LWOOBJID_EMPTY) {
		if (m_ActivityPlayers.contains(msg.userID)) RemoveActivityPlayerData(msg.userID);
	} else {
		std::erase_if(m_ActivityPlayers, [&msg](const auto& player) {
			return !msg.bRemoveOnlyInactive || !Game::entityManager->GetEntity(player.first);
		});
		m_DirtyActivityInfo = true;
	}
	Game::entityManager->SerializeEntity(m_Parent);
	return true;
}

bool ActivityComponent::MsgActivityUserExists(GameMessages::ActivityUserExists& msg) {
	msg.bExists = m_ActivityPlayers.contains(msg.userID) && Game::entityManager->GetEntity(msg.userID) != nullptr;
	return true;
}

bool ActivityComponent::MsgGetActivityUser(GameMessages::GetActivityUser& msg) {
	msg.userID = GetActivityUser();
	return true;
}

bool ActivityComponent::MsgGetAllActivityUsers(GameMessages::GetAllActivityUsers& msg) {
	msg.objects.clear();
	for (const auto& playerID : m_ActivityPlayers | std::views::keys) {
		if (playerID != LWOOBJID_EMPTY) msg.objects.push_back(playerID);
	}
	return true;
}

bool ActivityComponent::MsgCompleteActivity(GameMessages::CompleteActivity& msg) {
	CompleteActivity(msg.userID);
	return true;
}

bool ActivityComponent::MsgGetNumActivityUsers(GameMessages::GetNumActivityUsers& msg) {
	msg.numUsers = static_cast<uint32_t>(m_ActivityPlayers.size());
	return true;
}

bool ActivityComponent::MsgSetActivityUserData(GameMessages::SetActivityUserData& msg) {
	if (msg.typeIndex < 0 || msg.typeIndex > 9 || !m_ActivityPlayers.contains(msg.userID)) return true;
	SetActivityValue(msg.userID, static_cast<uint32_t>(msg.typeIndex), msg.value);
	return true;
}

bool ActivityComponent::MsgGetActivityUserData(GameMessages::GetActivityUserData& msg) {
	const auto it = m_ActivityPlayers.find(msg.userID);
	if (msg.typeIndex < 0 || msg.typeIndex > 9 || it == m_ActivityPlayers.end()) return true;
	msg.outValue = it->second[msg.typeIndex];
	return true;
}

bool ActivityComponent::MsgGetActivityID(GameMessages::GetActivityID& msg) {
	msg.activityID = GetActivityID();
	return true;
}

// The rating is the number of players in the user's instance, as the server's own activities rate it, unless the
// activity's script works it out (onDoCalculateActivityRating)
int32_t ActivityComponent::CalculateActivityRating(const LWOOBJID userID) {
	GameMessages::DoCalculateActivityRating rating;
	rating.target = m_Parent->GetObjectID();
	rating.userID = userID;
	rating.fValue1 = GetActivityValue(userID, 0);
	rating.fValue2 = GetActivityValue(userID, 1);
	rating.fValue3 = GetActivityValue(userID, 2);
	rating.fValue4 = GetActivityValue(userID, 3);
	rating.fValue5 = GetActivityValue(userID, 4);
	rating.outActivityRating = static_cast<int32_t>(GetInstance(userID).GetParticipants().size());
	m_Parent->HandleMsg(rating);
	return rating.outActivityRating;
}

ActivityComponent::RolledReward& ActivityComponent::GetRolledReward(const LWOOBJID userID) {
	const auto it = m_RolledRewards.find(userID);
	if (it != m_RolledRewards.end()) return it->second;
	auto& rolled = m_RolledRewards[userID];
	const auto reward = Loot::RollActivityReward(Game::entityManager->GetEntity(userID), GetActivityID(), CalculateActivityRating(userID));
	if (reward) rolled.reward = *reward;
	return rolled;
}

bool ActivityComponent::MsgDistributeActivityRewards(GameMessages::DistributeActivityRewards& msg) {
	auto* const player = Game::entityManager->GetEntity(msg.userID);
	if (!player) return true;
	// A reward already given is not given again: a new one is rolled
	const auto it = m_RolledRewards.find(msg.userID);
	if (it != m_RolledRewards.end() && it->second.given) m_RolledRewards.erase(it);
	auto& rolled = GetRolledReward(msg.userID);
	rolled.given = true;
	Loot::GiveActivityReward(player, m_Parent->GetObjectID(), GetActivityID(), rolled.reward);
	return true;
}

bool ActivityComponent::MsgGetActivityReward(GameMessages::GetActivityReward& msg) {
	const auto& reward = GetRolledReward(msg.playerID).reward;
	msg.rewardMoney = static_cast<int32_t>(reward.coins);
	auto* const objects = CDClientManager::GetTable<CDObjectsTable>();
	auto* const registry = CDClientManager::GetTable<CDComponentsRegistryTable>();
	const auto describe = [&](const LOT lot, const int32_t count, std::u16string& name, std::u16string& image, int32_t& stackSize) {
		name = GeneralUtils::ASCIIToUTF16(objects->GetByID(lot).name);
		const auto renderID = registry->GetByIDAndType(lot, eReplicaComponentType::RENDER, -1);
		if (renderID != -1) {
			auto query = CDClientDatabase::CreatePreppedStmt("SELECT icon_asset FROM RenderComponent WHERE id = ?;");
			query.bind(1, static_cast<int32_t>(renderID));
			auto result = query.execQuery();
			if (!result.eof() && !result.fieldIsNull(0)) image = GeneralUtils::ASCIIToUTF16(result.getStringField(0));
		}
		stackSize = count;
	};
	auto item = reward.items.begin();
	if (item != reward.items.end()) {
		describe(item->first, item->second, msg.rewardItem1Name, msg.rewardItem1Image, msg.rewardItem1StackSize);
		++item;
	}
	if (item != reward.items.end()) describe(item->first, item->second, msg.rewardItem2Name, msg.rewardItem2Image, msg.rewardItem2StackSize);
	return true;
}

void ActivityComponent::CompleteActivity(const LWOOBJID userID) {
	std::vector<LWOOBJID> users;
	if (userID == LWOOBJID_EMPTY) {
		for (const auto& playerID : m_ActivityPlayers | std::views::keys) users.push_back(playerID);
	} else if (m_ActivityPlayers.contains(userID)) {
		users.push_back(userID);
	}
	// The scripts' events can remove users, so each one is checked again before its turn
	for (const auto user : users) {
		if (!m_ActivityPlayers.contains(user)) continue;
		// A CompleteActivity from inside these events runs its own pass; this one carries on after it
		const auto outerUser = m_CompletingUser;
		const auto outerCounted = m_CompletionPlayCounted;
		m_CompletingUser = user;
		m_CompletionPlayCounted = false;
		GameMessages::DoCompleteActivityEvents events;
		events.target = m_Parent->GetObjectID();
		events.userID = user;
		events.fValue1 = GetActivityValue(user, 0);
		events.fValue2 = GetActivityValue(user, 1);
		events.fValue3 = GetActivityValue(user, 2);
		events.fValue4 = GetActivityValue(user, 3);
		events.fValue5 = GetActivityValue(user, 4);
		m_Parent->HandleMsg(events);
		CalculateActivityRating(user);
		GameMessages::UpdateActivityLeaderboard leaderboard;
		leaderboard.target = m_Parent->GetObjectID();
		leaderboard.userID = user;
		m_Parent->HandleMsg(leaderboard);
		GameMessages::ActivityLeaderboardUpdated updated;
		updated.target = m_Parent->GetObjectID();
		updated.userID = user;
		m_CompletingUser = outerUser;
		m_CompletionPlayCounted = outerCounted;
		m_Parent->HandleMsg(updated);
	}
}

ActivityComponent::ScriptTimer* ActivityComponent::FindScriptTimer(const std::string& name) {
	const auto it = std::ranges::find(m_ScriptTimers, name, &ScriptTimer::name);
	return it == m_ScriptTimers.end() ? nullptr : &*it;
}

bool ActivityComponent::MsgActivityTimerSet(GameMessages::ActivityTimerSet& msg) {
	if (FindScriptTimer(msg.name)) {
		LOG("Object %llu: duplicate activity timer %s", m_Parent->GetObjectID(), msg.name.c_str());
		return true;
	}
	m_ScriptTimers.push_back(ScriptTimer{ msg.name, msg.duration, msg.updateInterval });
	return true;
}

bool ActivityComponent::MsgActivityTimerGet(GameMessages::ActivityTimerGet& msg) {
	const auto* const timer = FindScriptTimer(msg.name);
	if (!timer) {
		LOG("Object %llu: no activity timer %s", m_Parent->GetObjectID(), msg.name.c_str());
		return true;
	}
	msg.timeElapsed = timer->elapsed;
	msg.timeRemaining = timer->duration - timer->elapsed;
	return true;
}

bool ActivityComponent::MsgActivityTimerStop(GameMessages::ActivityTimerStop& msg) {
	std::erase_if(m_ScriptTimers, [&msg](const ScriptTimer& timer) { return timer.name == msg.name; });
	return true;
}

bool ActivityComponent::MsgActivityTimerStopAllTimers(GameMessages::ActivityTimerStopAllTimers& msg) {
	m_ScriptTimers.clear();
	return true;
}

bool ActivityComponent::MsgActivityTimerReset(GameMessages::ActivityTimerReset& msg) {
	if (auto* const timer = FindScriptTimer(msg.name)) {
		timer->elapsed = 0.0f;
		timer->sinceUpdate = 0.0f;
	}
	return true;
}

bool ActivityComponent::MsgActivityTimerModify(GameMessages::ActivityTimerModify& msg) {
	if (auto* const timer = FindScriptTimer(msg.name)) timer->elapsed -= msg.timeToAdd;
	return true;
}

void ActivityComponent::Run(const float deltaTime) {
	if (!m_PendingTimerMessages.empty()) {
		const auto pending = std::move(m_PendingTimerMessages);
		m_PendingTimerMessages.clear();
		for (const auto& message : pending) {
			if (message.done) {
				GameMessages::ActivityTimerDone msg;
				msg.target = m_Parent->GetObjectID();
				msg.name = message.name;
				msg.timeElapsed = message.timeElapsed;
				m_Parent->HandleMsg(msg);
			} else {
				GameMessages::ActivityTimerUpdate msg;
				msg.target = m_Parent->GetObjectID();
				msg.name = message.name;
				msg.timeElapsed = message.timeElapsed;
				msg.timeRemaining = message.timeRemaining;
				m_Parent->HandleMsg(msg);
			}
		}
	}
	// Done is checked before update, so the last step of a timer may bring both; they reach the object next Run
	for (auto& timer : m_ScriptTimers) {
		timer.elapsed += deltaTime;
		timer.sinceUpdate += deltaTime;
		if (timer.duration >= 0.0f && timer.elapsed > timer.duration) {
			m_PendingTimerMessages.push_back({ true, timer.name, timer.elapsed });
		}
		if (timer.updateInterval > 0.0f && timer.sinceUpdate >= timer.updateInterval) {
			timer.sinceUpdate -= timer.updateInterval;
			m_PendingTimerMessages.push_back({ false, timer.name, timer.elapsed, timer.duration >= 0.0f ? timer.duration - timer.elapsed : -1.0f });
		}
	}
	std::erase_if(m_ScriptTimers, [](const ScriptTimer& timer) { return timer.duration >= 0.0f && timer.elapsed > timer.duration; });
}

bool ActivityComponent::MsgChargeActivityCost(GameMessages::ChargeActivityCost& msg) {
	auto* const user = Game::entityManager->GetEntity(msg.user);
	msg.bSucceeded = user && TakeCost(user);
	return true;
}

bool ActivityComponent::MsgSetActivityParams(GameMessages::SetActivityParams& msg) {
	if (msg.modifyMaxUsers) m_MaxUsers = std::max(msg.maxUsers, 0);
	if (msg.modifyActivityActive) m_ActivityActive = msg.activityActive;
	if (msg.activityID != -1) {
		m_ActivityID = msg.activityID;
		LoadActivityData(m_ActivityID);
		m_DirtyActivityInfo = true;
		Game::entityManager->SerializeEntity(m_Parent);
	}
	return true;
}

bool ActivityComponent::MsgUpdateActivityLeaderboard(GameMessages::UpdateActivityLeaderboard& msg) {
	if (!m_ActivityPlayers.contains(msg.userID)) return true;
	const bool completing = msg.userID != LWOOBJID_EMPTY && msg.userID == m_CompletingUser;
	const bool countPlay = !completing || !m_CompletionPlayCounted;
	if (completing) m_CompletionPlayCounted = true;
	LeaderboardManager::SaveScore(msg.userID, GetActivityID(), GetActivityValue(msg.userID, 0), GetActivityValue(msg.userID, 1), GetActivityValue(msg.userID, 2), countPlay);
	return true;
}

bool ActivityComponent::MsgRequestActivityEnter(GameMessages::NetGameMsgEvent<GameMessages::RequestActivityEnter>& event) {
	if (event.IsFromClient()) return false;
	GameMessages::AddActivityUser add;
	add.target = m_Parent->GetObjectID();
	add.userID = event.msg.userID;
	MsgAddActivityUser(add);
	if (event.msg.bStart) {
		m_ActivityActive = true;
		GameMessages::ActivityStart start;
		start.target = m_Parent->GetObjectID();
		start.Send(UNASSIGNED_SYSTEM_ADDRESS);
	}
	// The object's script hears it too (onRequestActivityEnter)
	return false;
}

#include "TeamsComponent.h"

#include "CDActivitiesTable.h"
#include "CDClientManager.h"
#include "CDZoneTableTable.h"
#include "Character.h"
#include "ChatPackets.h"
#include "ChatServerLink.h"
#include "ClientPackets.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GameMessages.h"
#include "ScriptMessages.h"
#include "dZoneManager.h"

#include <algorithm>

namespace {
	// Every player copy of the team in the world
	std::vector<TeamsComponent*> HoldersOf(const LWOOBJID teamID) {
		std::vector<TeamsComponent*> holders;
		for (auto* const entity : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::TEAMS)) {
			auto* const teams = entity->GetComponent<TeamsComponent>();
			if (teams && teams->GetTeamID() == teamID) holders.push_back(teams);
		}
		return holders;
	}

	// Sends RemoveTeamBuffs to each of members in this world who is not in remaining
	void RemoveTeamBuffs(const std::vector<LWOOBJID>& members, const std::vector<LWOOBJID>& remaining) {
		for (const auto member : members) {
			if (std::ranges::find(remaining, member) != remaining.end()) continue;
			GameMessages::RemoveTeamBuffs removeTeamBuffs;
			removeTeamBuffs.target = member;
			if (auto* const entity = Game::entityManager->GetEntity(member)) entity->HandleMsg(removeTeamBuffs);
		}
	}

	// The activities played in this world (their instanceMapID)
	std::vector<CDActivities> ActivitiesOfThisWorld() {
		const auto mapID = Game::zoneManager->GetZoneID().GetMapID();
		return CDClientManager::GetTable<CDActivitiesTable>()->Query([mapID](const CDActivities& activity) {
			return activity.instanceMapID == mapID;
		});
	}

	// The activity of this world has team members who are dead share no loot
	bool NoTeamLootOnDeath() {
		const auto activities = ActivitiesOfThisWorld();
		return std::ranges::any_of(activities, [](const CDActivities& activity) { return activity.noTeamLootOnDeath; });
	}

	std::u16string NameOf(const Entity& player) {
		const auto* const character = player.GetCharacter();
		return character ? GeneralUtils::UTF8ToUTF16(character->GetName()) : u"";
	}

	// The zone control object hears a player joined a local team
	void TellZoneControl(const LWOOBJID player, const uint32_t teamIndex) {
		auto* const zoneControl = Game::zoneManager->GetZoneControlObject();
		if (!zoneControl) return;
		GameMessages::PlayerAddedToLocalTeam added;
		added.target = zoneControl->GetObjectID();
		added.playerID = player;
		added.iTeamID = static_cast<int32_t>(teamIndex);
		zoneControl->HandleMsg(added);
	}

	void SendTo(const LWOOBJID player, ClientPackets::TeamGameMsg& msg) {
		const auto* const entity = Game::entityManager->GetEntity(player);
		if (!entity) return;
		msg.target = player;
		msg.Send(entity->GetSystemAddress());
	}
}

TeamsComponent::TeamsComponent(Entity* parent, const int32_t componentID) : Component(parent, componentID) {
	RegisterMsg(&TeamsComponent::MsgTeamGetSize);
	RegisterMsg(&TeamsComponent::MsgTeamIsOnWorldMember);
	RegisterMsg(&TeamsComponent::MsgTeamNotifyUpdateMissionTask);
	const auto playerID = m_Parent->GetObjectID();
	for (auto* const entity : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::TEAMS)) {
		const auto* const teammate = entity->GetComponent<TeamsComponent>();
		if (!teammate || teammate == this || !teammate->IsOnTeam() || !teammate->IsMember(playerID)) continue;
		SetTeam(teammate->m_TeamID, teammate->m_LootOption, teammate->m_Members, teammate->m_LootRound);
		m_LeaderID = teammate->m_LeaderID;
		m_IsLocal = teammate->m_IsLocal;
		m_LocalTeamIndex = teammate->m_LocalTeamIndex;
		m_NoLootOnDeath = teammate->m_NoLootOnDeath;
		m_MemberZones = teammate->m_MemberZones;
		// The player is here, whatever the teammate's copy last heard
		const auto self = std::ranges::find(m_Members, playerID) - m_Members.begin();
		if (static_cast<size_t>(self) < m_MemberZones.size()) m_MemberZones[self] = Game::zoneManager->GetZoneID();
		return;
	}
}

void TeamsComponent::OnTeamUpdate(const LWOOBJID teamID, const uint8_t lootOption, const std::vector<LWOOBJID>& members, const LWOOBJID leaderID, const bool local, const std::vector<LWOZONEID>& memberZones) {
	const auto holders = HoldersOf(teamID);
	if (holders.empty() && members.size() <= 1) return;

	const auto previous = holders.empty() ? std::vector<LWOOBJID>{} : holders.front()->m_Members;
	const auto lootRound = holders.empty() ? 0u : holders.front()->m_LootRound;

	// As the client: a player who left, and everyone when fewer than two are left, loses their copies of team buffs
	RemoveTeamBuffs(previous, members.size() < 2 ? std::vector<LWOOBJID>{} : members);

	for (auto* const holder : holders) {
		if (std::ranges::find(members, holder->m_Parent->GetObjectID()) == members.end()) holder->LeaveTeam();
	}

	for (const auto member : members) {
		auto* const teams = GetTeamsComponentOf(member);
		// A player on the world's local team has only that team here, as the client ignores the other while local
		if (!teams || (teams->m_IsLocal && teams->m_TeamID != teamID)) continue;
		teams->SetTeam(teamID, lootOption, members, lootRound);
		teams->m_LeaderID = leaderID;
		teams->m_IsLocal = local;
		teams->m_MemberZones = memberZones.size() == members.size() ? memberZones : std::vector<LWOZONEID>{};
	}
}

void TeamsComponent::OnTeamDeleted(const LWOOBJID teamID) {
	const auto holders = HoldersOf(teamID);
	if (holders.empty()) return;

	// The team broke up: everyone in it loses their copies of team buffs, as on the client
	RemoveTeamBuffs(holders.front()->m_Members, {});

	for (auto* const holder : holders) holder->LeaveTeam();
}

TeamsComponent* TeamsComponent::GetTeamsComponentOf(const LWOOBJID player) {
	auto* const entity = Game::entityManager->GetEntity(player);
	return entity ? entity->GetComponent<TeamsComponent>() : nullptr;
}

TeamsComponent* TeamsComponent::GetTeam(const Entity* player) {
	auto* const teams = player ? player->GetComponent<TeamsComponent>() : nullptr;
	return teams && teams->IsOnTeam() ? teams : nullptr;
}

TeamsComponent* TeamsComponent::GetTeam(const LWOOBJID player) {
	return GetTeam(Game::entityManager->GetEntity(player));
}

bool TeamsComponent::IsMember(const LWOOBJID player) const {
	return std::ranges::find(m_Members, player) != m_Members.end();
}

LWOZONEID TeamsComponent::GetMemberZone(const LWOOBJID player) const {
	const auto index = static_cast<size_t>(std::ranges::find(m_Members, player) - m_Members.begin());
	return index < m_MemberZones.size() ? m_MemberZones[index] : LWOZONEID(0, 0, 0);
}

bool TeamsComponent::IsOnWorldMember(const LWOOBJID player) const {
	if (!IsMember(player)) return false;
	if (m_MemberZones.empty()) return Game::entityManager->GetEntity(player) != nullptr;
	return GetMemberZone(player) == Game::zoneManager->GetZoneID();
}

std::vector<LWOOBJID> TeamsComponent::GetOnWorldMembers() const {
	std::vector<LWOOBJID> onWorld;
	for (const auto member : m_Members) if (IsOnWorldMember(member)) onWorld.push_back(member);
	return onWorld;
}

uint32_t TeamsComponent::GetSize(const bool onWorldOnly) const {
	return static_cast<uint32_t>(onWorldOnly ? GetOnWorldMembers().size() : m_Members.size());
}

bool TeamsComponent::MsgTeamIsOnWorldMember(GameMessages::TeamIsOnWorldMember& msg) {
	msg.bResult = IsOnWorldMember(msg.i64PlayerID);
	return true;
}

bool TeamsComponent::MsgTeamGetSize(GameMessages::TeamGetSize& msg) {
	msg.size = GetSize(msg.bOnWorldOnly);
	return true;
}

std::vector<LWOOBJID> TeamsComponent::GetLootMembers(const bool noLootOnDeath) const {
	std::vector<LWOOBJID> lootMembers;
	const bool skipDead = noLootOnDeath || m_NoLootOnDeath;
	const auto radius = GetTeamRadius(Game::zoneManager->GetZoneID().GetMapID());
	const auto playerID = m_Parent->GetObjectID();
	const auto position = m_Parent->GetPosition();
	for (const auto member : m_Members) {
		const auto* const entity = member == playerID ? m_Parent : Game::entityManager->GetEntity(member);
		// Not in this world (the player always is), or not loaded yet
		if (!entity || (member != playerID && !IsOnWorldMember(member))) continue;
		if (radius >= 0.0f && member != playerID && NiPoint3::DistanceSquared(position, entity->GetPosition()) > radius * radius) continue;
		if (skipDead) {
			GameMessages::IsDead isDead;
			if (isDead.Send(member) && isDead.bDead) continue;
		}
		lootMembers.push_back(member);
	}
	return lootMembers;
}

float TeamsComponent::GetTeamRadius(const uint32_t mapID) {
	const auto* const zone = CDZoneTableTable::Query(mapID);
	return zone && zone->teamRadius != 0.0f ? zone->teamRadius : DEFAULT_TEAM_RADIUS;
}

LWOOBJID TeamsComponent::GetNextLootOwner() {
	m_LootRound++;
	if (m_LootRound >= m_Members.size()) m_LootRound = 0;

	for (auto* const copy : CopiesInWorld()) copy->m_LootRound = m_LootRound;

	return m_Members[m_LootRound];
}

void TeamsComponent::SetTeam(const LWOOBJID teamID, const uint8_t lootOption, const std::vector<LWOOBJID>& members, const uint32_t lootRound) {
	m_TeamID = teamID;
	m_LootOption = lootOption;
	m_Members = members;
	m_LootRound = lootRound;
}

void TeamsComponent::LeaveTeam() {
	m_TeamID = LWOOBJID_EMPTY;
	m_LootOption = 0;
	m_Members.clear();
	m_LootRound = 0;
	m_LeaderID = LWOOBJID_EMPTY;
	m_IsLocal = false;
	m_LocalTeamIndex = 0;
	m_NoLootOnDeath = false;
	m_MemberZones.clear();
}

std::vector<TeamsComponent*> TeamsComponent::CopiesInWorld() const {
	std::vector<TeamsComponent*> copies;
	for (const auto member : m_Members) {
		auto* const teams = GetTeamsComponentOf(member);
		if (teams && teams->m_TeamID == m_TeamID) copies.push_back(teams);
	}
	return copies;
}

bool TeamsComponent::IsLocalTeamActivity(const CDActivities& activity) {
	return activity.maxTeams >= 1 && activity.maxTeamSize >= 2;
}

uint32_t TeamsComponent::LocalTeamCount() {
	uint32_t count = 1;
	for (const auto& activity : ActivitiesOfThisWorld()) {
		if (IsLocalTeamActivity(activity)) count = std::max(count, activity.maxTeams);
	}
	return count;
}

bool TeamsComponent::IsLocalTeamWorld() {
	const auto activities = ActivitiesOfThisWorld();
	return std::ranges::any_of(activities, IsLocalTeamActivity);
}

void TeamsComponent::SetLocalTeam(const std::vector<LWOOBJID>& members, const bool noLootOnDeath, const uint32_t lootRound, const uint32_t teamIndex) {
	SetTeam(members.size() >= 2 ? LOCAL_TEAM_ID + teamIndex : LWOOBJID_EMPTY, 0, members, lootRound);
	m_LeaderID = LWOOBJID_EMPTY;
	m_IsLocal = true;
	m_LocalTeamIndex = teamIndex;
	m_NoLootOnDeath = noLootOnDeath;
	m_MemberZones.assign(members.size(), Game::zoneManager->GetZoneID());
}

void TeamsComponent::OnPlayerLoaded() {
	if (!IsLocalTeamWorld()) return;
	const auto playerID = m_Parent->GetObjectID();
	if (m_IsLocal && IsMember(playerID)) return;

	// Going into an activity world ends the invite team (live: its members are told when the player has loaded)
	ChatPackets::ActivityWorldEntered entered;
	entered.playerID = playerID;
	ChatServerLink::Send(entered);

	// Whoever is on each local team already, in the order they came (every copy of a team has the same list)
	const auto teamCount = LocalTeamCount();
	std::vector<std::vector<LWOOBJID>> teamMembers(teamCount);
	std::vector<uint32_t> lootRounds(teamCount, 0);
	for (auto* const entity : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::TEAMS)) {
		const auto* const teams = entity->GetComponent<TeamsComponent>();
		if (!teams || teams == this || !teams->m_IsLocal || teams->m_LocalTeamIndex >= teamCount) continue;
		auto& known = teamMembers[teams->m_LocalTeamIndex];
		if (teams->m_Members.size() <= known.size()) continue;
		known = teams->m_Members;
		lootRounds[teams->m_LocalTeamIndex] = teams->m_LootRound;
	}

	// The team with the fewest players, the first of those
	uint32_t teamIndex = 0;
	for (uint32_t index = 1; index < teamCount; index++) {
		if (teamMembers[index].size() < teamMembers[teamIndex].size()) teamIndex = index;
	}
	const auto previous = teamMembers[teamIndex];
	const auto lootRound = lootRounds[teamIndex];

	ClientPackets::SetLocalTeam setLocal;
	setLocal.bIsLocal = true;
	SendTo(playerID, setLocal);

	auto members = previous;
	members.push_back(playerID);
	const bool noLootOnDeath = NoTeamLootOnDeath();
	for (const auto member : members) {
		if (auto* const teams = GetTeamsComponentOf(member)) teams->SetLocalTeam(members, noLootOnDeath, lootRound, teamIndex);
	}
	TellZoneControl(playerID, teamIndex);
	if (members.size() < 2) return;

	// DLU has no free trial players
	ClientPackets::TeamCreateLocal create;
	for (const auto member : members) create.members.emplace_back(member, false);
	SendTo(playerID, create);
	if (previous.size() == 1) {
		SendTo(previous.front(), create);
		return;
	}

	ClientPackets::TeamAddPlayer add;
	add.bLocal = true;
	add.bNoLootOnDeath = noLootOnDeath;
	add.i64PlayerID = playerID;
	add.wsPlayerName = NameOf(*m_Parent);
	for (const auto member : previous) SendTo(member, add);
}

void TeamsComponent::LeaveLocalTeam(const bool tellPlayer) {
	if (!m_IsLocal) return;
	const auto playerID = m_Parent->GetObjectID();
	auto remaining = m_Members;
	std::erase(remaining, playerID);

	// As a chat team's: the leaver, and everyone when fewer than two are left, loses their copies of team buffs
	if (IsOnTeam()) RemoveTeamBuffs(m_Members, remaining.size() < 2 ? std::vector<LWOOBJID>{} : remaining);

	ClientPackets::TeamRemovePlayer remove;
	remove.bLocal = true;
	remove.i64LeaderID = LWOOBJID_EMPTY;
	remove.i64PlayerID = playerID;
	remove.wsPlayerName = NameOf(*m_Parent);
	for (const auto member : remaining) {
		auto* const teams = GetTeamsComponentOf(member);
		if (!teams || !teams->m_IsLocal) continue;
		teams->SetLocalTeam(remaining, teams->m_NoLootOnDeath, teams->m_LootRound, teams->m_LocalTeamIndex);
		SendTo(member, remove);
	}
	if (tellPlayer) SendTo(playerID, remove);
	LeaveTeam();
}

void TeamsComponent::Preshutdown() {
	LeaveLocalTeam(false);
}

bool TeamsComponent::MsgTeamNotifyUpdateMissionTask(GameMessages::TeamNotifyUpdateMissionTask& msg) {
	// A copy: an update can change the team
	const auto members = m_Members;
	for (const auto member : members) {
		if (member == msg.originalUpdatee) continue;
		auto* const entity = Game::entityManager->GetEntity(member);
		if (!entity) continue;
		GameMessages::UpdateMissionTask update;
		update.target = member;
		update.taskTarget = msg.taskTarget;
		update.value = msg.value;
		update.value2 = msg.value2;
		update.taskType = msg.taskType;
		update.wsValue = msg.wsValue;
		update.fromTeam = true;
		entity->HandleMsg(update);
	}
	return true;
}

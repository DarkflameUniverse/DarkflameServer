// The property's reputation: visitors are followed once a minute while this is the property of the world
#include "PropertyManagementComponent.h"

#include <chrono>
#include <ctime>
#include <set>

#include "Character.h"
#include "Database.h"
#include "DashboardNotify.h"
#include "dConfig.h"
#include "dZoneManager.h"
#include "eGameMasterLevel.h"
#include "EconomyLedger.h"
#include "Entity.h"
#include "Game.h"
#include "PlayerManager.h"
#include "PropertyRent.h"
#include "PropertyReputation.h"
#include "PropertyTemplateRules.h"
#include "Zone.h"
#include "User.h"

namespace {
	using namespace PropertyReputationRules;
	constexpr auto INTERVAL = std::chrono::seconds(60);

	Position PositionOf(const Entity* entity) {
		const auto p = entity->GetPosition();
		return { p.x, p.y, p.z };
	}
}

void PropertyManagementComponent::Run(float deltaTime) {
	if (Instance() != this) return;
	TickReputation(std::chrono::steady_clock::now());
}

void PropertyManagementComponent::LoadReputationOwner() {
	reputationPropertyId = propertyId;
	reputationOwnerAccount = 0;
	reputationLinked.clear();
	reputationVisitors.clear();
	reputationDay = 0;
	const auto info = Database::Get()->GetPropertyInfo(propertyId);
	const auto ownerInfo = info ? Database::Get()->GetCharacterInfo(info->ownerId) : std::nullopt;
	if (!ownerInfo) return;
	reputationOwnerAccount = ownerInfo->accountId;
	for (const auto& linked : Database::Get()->GetLinkedAccounts(reputationOwnerAccount)) reputationLinked.insert(linked.accountId);
}

void PropertyManagementComponent::FlushReputation(const uint32_t accountId, ReputationVisitor& visitor, const int64_t points) {
	if (!visitor.eligible || (points <= 0 && visitor.pendingSeconds <= 0)) return;
	Database::Get()->AddPropertyReputation(reputationPropertyId, accountId, reputationDay, points, visitor.pendingSeconds);
	visitor.pendingSeconds = 0;
}

void PropertyManagementComponent::TickReputation(const std::chrono::steady_clock::time_point nowSteady) {
	if (nowSteady - reputationLastTick < INTERVAL) return;
	reputationLastTick = nowSteady;

	if (propertyId == LWOOBJID_EMPTY || GetOwnerId() == LWOOBJID_EMPTY) return;
	if (Game::config->GetValue("property_reputation_enabled") == "0") return;
	if (propertyId != reputationPropertyId) LoadReputationOwner();
	if (reputationOwnerAccount == 0) return;

	auto params = PropertyReputation::LoadParams();
	// The level's property path multiplies the reputation as read (1 on every live property)
	params.multiplier *= PropertyTemplateRules::PathReputationMultiplier(Game::zoneManager->GetZone()->GetPaths());
	const auto* row = PropertyRent::WorldTemplate(Game::zoneManager->GetZoneID().GetMapID());
	const int32_t perMinute = row ? row->reputationPerMinute : 1;
	const auto now = static_cast<int64_t>(std::time(nullptr));
	const auto day = EconomyLedger::Today();
	if (day != reputationDay) {
		reputationDay = day;
		reputationToday = Database::Get()->GetPropertyReputationOnDay(reputationPropertyId, day);
	}

	std::set<uint32_t> present;
	int64_t gained = 0;
	for (auto* player : PlayerManager::GetAllPlayers()) {
		auto* character = player ? player->GetCharacter() : nullptr;
		auto* user = character ? character->GetParentUser() : nullptr;
		if (!user) continue;
		const auto accountId = user->GetAccountID();
		// One visitor per account, however many of its characters are here
		if (!present.insert(accountId).second) continue;

		auto it = reputationVisitors.find(accountId);
		if (it == reputationVisitors.end() || it->second.playerId != player->GetObjectID()) {
			ReputationVisitor tracked;
			tracked.playerId = player->GetObjectID();
			tracked.last = PositionOf(player);
			tracked.visit.enteredAt = now;
			tracked.visit.day = day;
			tracked.eligible = Eligible(accountId, reputationOwnerAccount, reputationLinked, user->GetMaxGMLevel() > eGameMasterLevel::CIVILIAN, params);
			if (tracked.eligible) {
				const auto history = Database::Get()->GetPropertyVisitorHistory(reputationPropertyId, accountId, day, PropertyReputation::RepeatDays());
				tracked.visit.visitorToday = history.today;
				tracked.visit.repeatFactor = RepeatFactor(history.previousDays, params.repeatFalloff);
			}
			if (it != reputationVisitors.end()) FlushReputation(accountId, it->second, 0);
			reputationVisitors[accountId] = tracked;
			continue;
		}

		auto& tracked = it->second;
		if (!tracked.eligible) continue;
		const auto position = PositionOf(player);
		const bool active = Moved(tracked.last, position);
		tracked.last = position;
		tracked.pendingSeconds += std::chrono::duration_cast<std::chrono::seconds>(INTERVAL).count();
		const auto points = OnMinute(tracked.visit, params, perMinute, now, day, active, reputationToday);
		if (points > 0) {
			FlushReputation(accountId, tracked, points);
			gained += points;
		}
	}

	// Visitors who left: keep the time they spent
	for (auto it = reputationVisitors.begin(); it != reputationVisitors.end();) {
		if (present.contains(it->first)) { ++it; continue; }
		FlushReputation(it->first, it->second, 0);
		it = reputationVisitors.erase(it);
	}

	if (gained > 0) {
		AddReputation(static_cast<uint32_t>(gained));
		DashboardNotify::Changed("properties", reputationPropertyId);
	}
}

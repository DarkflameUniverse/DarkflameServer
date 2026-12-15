#pragma once
#include <functional>
#include <optional>
#include <vector>

#include "Entity.h"
#include "eMissionState.h"


enum class PreconditionType
{
	ItemEquipped,
	ItemNotEquipped,
	HasItem,
	DoesNotHaveItem,
	HasAchievement,
	MissionAvailable,
	OnMission,
	MissionComplete,
	PetDeployed,
	HasFlag,
	WithinShape,
	InBuild,
	TeamCheck, // the player's minigame team (the zone control object's)
	IsPetTaming,
	HasFaction,
	DoesNotHaveFaction,
	HasRacingLicence,
	DoesNotHaveRacingLicence,
	LegoClubMember,
	NoInteraction,
	NotFreeTrial,
	MissionActive,
	HasLevel,
	DoesNotHaveFlag = 23
};


// The situation a precondition is checked in. A Preconditions row's validContexts has one bit for each context it
// applies in (LWOPreconditionComponent::CheckPrecondition).
enum class PreconditionContext : int32_t {
	None = -1,     // using or equipping an item, and every check that is not about an item
	VendorBuy = 0,
	VendorList = 1,
	BoundItem = 2  // equipping an item that is bound to the player
};

struct ItemCost {
	LOT lot{ LOT_NULL };
	uint32_t count{ 0 };
	bool operator==(const ItemCost&) const = default;
};

class Precondition final
{
public:
	explicit Precondition(uint32_t condition);

	// requestingID: the object the check is for (the item being used); reason, when given, gets why it failed (a
	// "within shape" precondition's altMessage, else empty)
	bool Check(Entity* player, PreconditionContext context = PreconditionContext::None, LWOOBJID requestingID = LWOOBJID_EMPTY, std::u16string* reason = nullptr) const;

	// The "within shape" check: every object of each LOT is asked CheckWithinBounds for the player's position
	// (requestingObj = requestingID, halfExtents 1,1,1). The first in bounds passes; otherwise the reason is the
	// altMessage of the nearest object that could check.
	static bool CheckWithinShape(Entity* player, const std::vector<uint32_t>& lots, LWOOBJID requestingID, std::u16string* reason);

	// The failure reason the client does not show
	static constexpr const char16_t* DONT_DISPLAY_REASON = u"__DONT_DISPLAY_DIALOG__";

	// Whether a row with these validContexts is checked in a context; where it is not, the precondition passes.
	// With a context, its bit has to be set. Without one, rows that only name the two vendor contexts or the bound
	// item one (a value under 5) are left out.
	static bool AppliesIn(uint64_t validContexts, PreconditionContext context);

	// The items a HasItem precondition takes as a cost (a quickbuild's): the first of its LOTs the player has enough
	// of, and how many. Nothing for other types or when the player has none of them.
	std::optional<ItemCost> GetItemCost(Entity* player) const;

	// The pick GetItemCost makes, given how many of a LOT the player has
	static std::optional<ItemCost> PickItemCost(const std::vector<uint32_t>& lots, uint32_t count, const std::function<uint32_t(LOT)>& lotCount);

	PreconditionType GetType() const { return type; }
	const std::vector<uint32_t>& GetValues() const { return values; }
	uint32_t GetCount() const { return count; }

	// Whether a precondition listing several values is met by any one of them (true) or needs every one (false)
	static bool MetByAnyValue(PreconditionType type);

	// The racing licence level the HasRacingLicence types compare their value with: 1 once the mission that makes
	// the player a licensed racer has been completed, 0 before (LWORacingMissions::SendMessage)
	static uint32_t RacingLicenceLevel(eMissionState licenceMission);

	// That mission
	static constexpr uint32_t RACING_LICENCE_MISSION = 637;

	// Whether a player in this minigame team (0: none) meets a TeamCheck value, a team number
	static bool MinigameTeamPasses(uint32_t team, uint32_t value);

	// Whether holding this many of a LOT meets a HasItem (enough) or a DoesNotHaveItem (fewer) precondition
	static bool ItemCountPasses(PreconditionType type, uint32_t held, uint32_t count);

private:
	bool CheckValue(Entity* player, uint32_t value, LWOOBJID requestingID, std::u16string* reason) const;

	PreconditionType type;

	std::vector<uint32_t> values;

	uint32_t count;

	// Every context, for a row that does not say
	uint64_t validContexts{ ~0ULL };
};


class PreconditionExpression final
{
public:
	explicit PreconditionExpression(const std::string& conditions);

	// Whether every group passes. With showTooltip, the player is told which preconditions of a failed group they do
	// not meet (NotifyClientFailedPrecondition); the client's CheckUseRequirements has the same flag (bShowTooltip).
	// requestingID: the object the check is for (the item being used), given to "within shape" checks
	bool Check(Entity* player, PreconditionContext context = PreconditionContext::None, bool showTooltip = true, LWOOBJID requestingID = LWOOBJID_EMPTY) const;

	// The item costs of the HasItem preconditions in this expression that the player meets
	std::vector<ItemCost> GetItemCosts(Entity* player) const;

	// The groups of a precondition list, as the client splits it: groups at any of ",;:" (all have to pass), the
	// alternatives of a group at "|" (one has to pass)
	static std::vector<std::vector<uint32_t>> Parse(const std::string& conditions);

private:
	std::vector<std::vector<uint32_t>> m_Groups;

	bool empty = false;
};

class Preconditions final
{
public:
	static bool Check(Entity* player, uint32_t condition, PreconditionContext context = PreconditionContext::None, LWOOBJID requestingID = LWOOBJID_EMPTY, std::u16string* reason = nullptr);

	static const Precondition& Get(uint32_t condition);

	static PreconditionExpression CreateExpression(const std::string& conditions);

	~Preconditions();

private:
	static std::map<uint32_t, Precondition*> cache;
};

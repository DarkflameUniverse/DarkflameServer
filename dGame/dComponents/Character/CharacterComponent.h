#ifndef CHARACTERCOMPONENT_H
#define CHARACTERCOMPONENT_H

#include "eGameMasterLevel.h"
#include "dCommonVars.h"
#include "RakNetTypes.h"
#include "Character.h"
#include "Component.h"
#include <string>
#include "CDMissionsTable.h"
#include "CDSmashableChainTable.h"
#include "tinyxml2.h"
#include "eReplicaComponentType.h"
#include <array>
#include <map>
#include <set>
#include "Loot.h"
#include "StatisticID.h"
#include "eInventoryType.h"
#include <optional>
#include <chrono>
#include <vector>
#include <limits>

struct ObjectLoadState;

enum class eGameActivity : uint32_t;
enum class eLootSourceType : uint32_t;

class Item;

namespace GameMessages {
	struct TransferToLastNonInstance;
	struct GetCurrency;
	struct Die;
	struct GetObjectReportInfo;
	struct SetCurrency;
	struct ConfirmDonationOnPlayer;
	struct CancelDonationOnPlayer;
	struct BuildExitConfirmation;
	struct PickupCurrency;
	struct SetTooltipFlag;
	struct RequestUse;
	struct CinematicUpdate;
	struct GetFactionTokenType;
	struct SmashedObject;
	struct CheckSmashchainOverride;
	struct MatchRequest;
	struct RequestActivitySummaryLeaderboardData;
	struct ActivityStateChangeRequest;
	struct SetLastCustomBuild;
	struct ModifyPlayerZoneStatistic;
	struct UpdatePlayerStatistic;
	struct CelebrationCompleted;
	struct SendActivitySummaryLeaderboardData;
	struct ParseChatMessage;
	struct ReportBug;
	struct GetHotPropertyData;
	struct VerifyAck;
	struct ModularAssemblyNIFCompleted;
	struct PlayerLoaded;
	struct MessageBoxRespond;
}

/**
 * The statistics that can be achieved per zone
 */
/**
 * Where a coin change came from, as live filled SetCurrency (18,417 live SetCurrency):
 * pickups carry the position the client picked the coins up at (the client starts the coin animation there);
 * mission, achievement and activity rewards name the player (LOT 1); vendors name the vendor and its LOT;
 * trades carry the trade ID. Everything else (death, mail) names nothing.
 */
struct CoinSource {
	NiPoint3 position{ NiPoint3Constant::ZERO };
	LWOOBJID object{ LWOOBJID_EMPTY };
	LOT lot{ LOT_NULL };
	LWOOBJID tradeID{ LWOOBJID_EMPTY };

	static CoinSource Object(const Entity& source);
	static CoinSource Position(const NiPoint3& position);
	static CoinSource Trade(LWOOBJID tradeID);
};

struct ZoneStatistics {
	uint64_t m_AchievementsCollected;
	int64_t m_BricksCollected;
	uint64_t m_CoinsCollected;
	uint64_t m_EnemiesSmashed;
	uint64_t m_QuickBuildsCompleted;

	bool operator==(const ZoneStatistics& rhs) const = default;
};

/**
 * Represents a character, including their rockets and stats
 */
class CharacterComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::CHARACTER;

	// The client's allocator for this type (ObjectLoader2::DoObjectComponentLoad calls it in load order)
	static void Allocator(Entity& entity, ObjectLoadState& state);

	CharacterComponent(Entity* parent, const int32_t componentID, Character* character, const SystemAddress& systemAddress);
	~CharacterComponent() override;

	void LoadFromSaveData(const tinyxml2::XMLDocument& doc) override;

	/**
	 * The player leaves the world (the client's character PreShutdown tells the zone control object, PlayerExit):
	 * the property object, the zone control object, every scripted activity, build border and quickbuild hear it,
	 * each once, in that order
	 */
	void Preshutdown() override;
	void WriteSaveData(tinyxml2::XMLDocument& doc) override;

	void Serialize(RakNet::BitStream& outBitStream, bool bIsInitialUpdate) override;

	/**
	 * Updates the rocket configuration using a LOT string separated by commas
	 * @param config the rocket config to use
	 */
	void SetLastRocketConfig(std::u16string config);

	/**
	 * Keeps the rocket build the client reports (SetLastCustomBuild) as char@lcbp, without changing whether the
	 * player lands on the next load
	 */
	void SetLastCustomBuild(const std::u16string& tokenizedLOTList) { m_LastRocketConfig = tokenizedLOTList; }
	bool GetIsLanding() const { return m_IsLanding; }

	/**
	 * Marks that a launchpad sent the player to another world: the next load of the character (in that world) is an
	 * arrival by rocket and sends the landing with the rocket's parts. Saved with the character as char@lpnd and spent
	 * by that load. Every other way into a world (instance or minigame transfers, respawns, logins) loads without it.
	 */
	void SetLandingPending(bool pending) { m_LandingPending = pending; }
	bool GetLandingPending() const { return m_LandingPending; }

	/**
	 * Constructions written while this is set tell the client there is no world transition to show (state 3 instead
	 * of 0 or the rocket landing). For the one construction a client gets of its own player after a seamless instance
	 * move (docs/SeamlessTransfer.md).
	 */
	void SetKeepClientScene(const bool value) { m_KeepClientScene = value; }

	/**
	 * Find a player's rocket
	 * @param player the entity that triggered the event
	 * @return rocket
	 */
	Item* GetRocket(Entity* player);

	/**
	 * Equip a player's rocket
	 * @param player the entity that triggered the event
	 * @return rocket
	 */
	Item* RocketEquip(Entity* player);

	/**
	 * Find a player's rocket and unequip it
	 * @param player the entity that triggered the event
	 */
	void RocketUnEquip(Entity* player);

	/**
	 * Gets the universe score of the entity
	 * @return the universe score of the entity
	 */
	const int64_t GetUScore() const { return m_Uscore; }

	/**
	 * Sets the universe score for this entity
	 * @param uscore the universe score to set
	 * @param source why it changed, for the economy reports (see EconomyLedger for sources beyond eLootSourceType)
	 */
	void SetUScore(int64_t uscore, uint32_t source);

	/**
	 * Gets the current activity that the character is partaking in, see ScriptedActivityComponent for more details
	 * @return the current activity that the character is partaking in
	 */
	const eGameActivity GetCurrentActivity() const { return m_CurrentActivity; }

	/**
	 * Set the current activity of the character, see ScriptedActivityComponent for more details
	 * @param currentActivity the activity to set
	 */
	void SetCurrentActivity(eGameActivity currentActivity);

	/**
	 * Writes the current activity block in the next update even though it did not change
	 */
	void RewriteCurrentActivity() { m_DirtyCurrentActivity = true; }

	/**
	 * Gets if the entity is currently racing
	 * @return whether the entity is currently racing
	 */
	const bool GetIsRacing() const { return m_IsRacing; }

	/**
	 * Sets the state of whether the character is racing
	 * @param isRacing whether the character is racing
	 */
	void SetIsRacing(bool isRacing) { m_IsRacing = isRacing; }

	/**
	 * Gets whether this character has PvP enabled, allowing combat between players
	 * @return
	 */
	bool GetPvpEnabled() const;

	/**
	 * Whether another player is a PvP target for this one: never itself; otherwise both have PvP on and they are not
	 * on the same minigame team (team 0 is none)
	 */
	bool IsPvpTarget(const Entity& other) const;

	/**
	 * The character's guild as other players see it (docs/Guilds.md): guildName is empty while the name waits for
	 * moderation, and guildID 0 is no guild. Serializes again when it changed.
	 */
	void SetGuild(LWOOBJID guildID, const std::u16string& guildName);
	LWOOBJID GetGuildID() const { return m_GuildID; }
	const std::u16string& GetGuildName() const { return m_GuildName; }

	/**
	 * Returns the characters lifetime reputation
	 * @return The lifetime reputation of this character.
	 */
	int64_t GetReputation() { return m_Reputation; };

	/**
	 * Sets the lifetime reputation of the character to newValue
	 * @param newValue the value to set reputation to
	 */
	void SetReputation(int64_t newValue) { m_Reputation = newValue; };

	/**
	 * Sets the current value of PvP combat being enabled
	 * @param value whether to enable PvP combat
	 */
	void SetPvpEnabled(bool value);

	/**
	 * Gets the object ID of the rocket that was last used, allowing it to be rendered on launch pads
	 * @return the object ID of the rocket that was last used, if available
	 */
	LWOOBJID GetLastRocketItemID() const { return m_LastRocketItemID; }

	/**
	 * Sets the object ID of the last used rocket
	 * @param lastRocketItemID the object ID of the last used rocket
	 */
	void SetLastRocketItemID(LWOOBJID lastRocketItemID) { m_LastRocketItemID = lastRocketItemID; }

	/**
	 * Gets the name of this character
	 * @return the name of this character
	 */
	std::string GetName() const { return m_Character->GetName(); }

	/**
	 * Sets the GM level of the character, should be called in the entity. Here it's set for serialization
	 * @param gmlevel the gm level to set
	 */
	void SetGMLevel(eGameMasterLevel gmlevel);

	/**
	 * Initializes the player statistics from the string stored in the XML
	 * @param statisticsString the string to parse
	 */
	void InitializeStatisticsFromString(const std::string& statisticsString);

	/**
	 * Initializes all the statistics with empty stats when there's no stats available up until that point
	 */
	void InitializeEmptyStatistics();

	/**
	 * Turns character statistics into a stats string
	 * @return the statistics of the character as a string, in order, split by semicolon (;)
	 */
	std::string StatisticsToString() const;

	/**
	 * Updates the statistics for when a user completes a mission
	 * @param mission the mission info to track
	 */
	void TrackMissionCompletion(bool isAchievement);

	/**
	 * Tells this player's client one more of a zone statistic in the current zone, as live did for
	 * "QuickBuildsCompleted" and "AchievementsCompleted" (ModifyPlayerZoneStatistic: not set, value 1, this map).
	 * The client counts enemies, coins and bricks itself.
	 */
	void SendZoneStatisticIncrement(const std::u16string& statName) const;

	/**
	 * Handles statistics related to collecting heart flags and imagination bricks
	 * @param lot the lot of the object that was collected
	 */
	void TrackLOTCollection(LOT lot);

	/**
	 * The statistic a power-up counts towards, from what its pickup skill restores (life, armor or imagination)
	 * @param lot the LOT that was picked up
	 * @return the statistic, or nothing when the LOT is not such a power-up
	 */
	static std::optional<StatisticID> GetPowerUpStatistic(LOT lot);

	/**
	 * Handles a change in health and updates the statistics: healing applied (DestroyableComponent::Heal) or health lost
	 * @param health the health delta
	 */
	void TrackHealthDelta(int32_t health);

	/**
	 * Handles a change in imagination and updates the statistics: restored (DestroyableComponent::Imagine, 0 included)
	 * or spent
	 * @param imagination the imagination delta
	 */
	void TrackImaginationDelta(int32_t imagination);

	/**
	 * Handles armor repaired (DestroyableComponent::Repair, 0 included) and updates the statistics
	 * @param armor the armor delta
	 */
	void TrackArmorDelta(int32_t armor);

	/**
	 * Counts items added to the inventory the client was told about (AddItemToInventoryClientSync): live followed
	 * every add to the bricks inventory with BricksCollected (the count), whatever the source.
	 */
	void TrackItemsAdded(eInventoryType inventoryType, uint32_t count);

	/**
	 * Handles completing a rebuild by updating the statistics
	 */
	void TrackQuickBuildComplete();

	/**
	 * Tracks a player completing the race, also updates stats
	 * @param won whether the player won the race
	 */
	void TrackRaceCompleted(bool won);

	/**
	 * Tracks an updated position for a player: MetersTraveled (DistanceDriven while racing). The whole meters count at
	 * once; the client is told in batches, as live did (MetersTraveled once METERS_TRAVELED_BATCH have gathered,
	 * DistanceDriven every DISTANCE_DRIVEN_INTERVAL seconds), and the rest when the player leaves the world
	 * (FlushMovementStatistics).
	 */
	void TrackPositionUpdate(const NiPoint3& newPosition);

	/**
	 * Tells the client the meters it hasn't been told yet (live sent a last MetersTraveled, 0 included, after the
	 * player's objects were taken down on leaving the world).
	 */
	void FlushMovementStatistics();

	// How many unsent MetersTraveled make live send them (live's values: nearly all 25 to 33 while moving)
	static constexpr uint64_t METERS_TRAVELED_BATCH = 25;
	// How often DistanceDriven went out while racing (live: every few hundred packets, about 1300 units at race speed; inferred)
	static constexpr float DISTANCE_DRIVEN_INTERVAL = 10.0f;

	/**
	 * Handles a zone statistic update
	 * @param zoneID the zone that the stat belongs to
	 * @param name the name of the stat
	 * @param value the delta update for the stat
	 */
	void HandleZoneStatisticsUpdate(LWOMAPID zoneID, const std::u16string& name, int32_t value);

	/**
	 * Allows one to generically update a statistic
	 * @param updateID the 1-indexed ID of the statistic in the order of definition below
	 * @param updateValue the value to update the statistic with
	 * @param fromClient whether the client reported it; those are not trusted for the dashboard's daily totals
	 */
	void UpdatePlayerStatistic(StatisticID updateID, uint64_t updateValue = 1, bool fromClient = false);

	/**
	 * Sends UpdatePlayerStatistic to the player: the client adds updateValue to the passport statistic. Live sent it
	 * for every statistic the server counted (docs/CaptureUnknowns.md).
	 */
	void SendPlayerStatistic(StatisticID updateID, uint64_t updateValue) const;

	/**
	 * Add a venture vision effect to the player minimap.
	 */
	void AddVentureVisionEffect(std::string ventureVisionType);

	/**
	 * Remove a venture vision effect from the player minimap.
	 * When an effect hits 0 active effects, it is deactivated.
	 */
	void RemoveVentureVisionEffect(std::string ventureVisionType);

	/**
	 * Update the client minimap to reveal the specified factions
	 */
	void UpdateClientMinimap(bool showFaction, std::string ventureVisionType) const;

	/**
	 * Send the client every venture vision effect that is on. Effects from equipped items are added while the
	 * character loads, before the client's UI exists, so they are sent again once the player has loaded.
	 */
	void ResendVentureVision() const;

	void SetCurrentInteracting(LWOOBJID objectID) { m_CurrentInteracting = objectID; };

	LWOOBJID GetCurrentInteracting() const { return m_CurrentInteracting; };

	/**
	 * Sends a player to another zone with an optional clone ID
	 *
	 * @param zoneId zoneID for the new instance.
	 * @param cloneId cloneID for the new instance.
	 */
	void SendToZone(LWOMAPID zoneId, LWOCLONEID cloneId = 0) const;

	/**
	 * What live sent this player right before TRANSFER_TO_WORLD when they launched to another zone (131 captured
	 * launches): player flag 32 set, TransferToZone (transfer check on), TransferToZoneCheckedIM (no queue), flag 32
	 * cleared. The spawn point is the character's target scene; no position or rotation; the clone only for properties.
	 */
	void SendZoneTransferNotice(LWOMAPID zoneID, LWOCLONEID cloneID) const;

	/**
	 * Answers the player's PlayerLoaded the way live did (235 of 237 loads): PlayerReady to the player, then to the
	 * zone control object, whose client scripts wait for it. zoneControl is null when the zone has none.
	 */
	void SendPlayerReady(const Entity* zoneControl) const;

	/**
	 * Ends the player's load the way live did: ServerDoneLoadingAllObjects, then PlayerReachedRespawnCheckpoint with
	 * where the player respawns in this zone (143 of 157 captured loads send the pair back to back, with a rotation).
	 * That is their saved checkpoint for the zone when they have one (DLU saves no rotation for it, so it goes
	 * unrotated), otherwise the spot and facing they loaded in at.
	 */
	void SendDoneLoading(const NiPoint3& spawnPosition, const NiQuaternion& spawnRotation) const;

	const SystemAddress& GetSystemAddress() const;

	const NiPoint3& GetRespawnPosition() const { return m_respawnPos; };

	void SetRespawnPos(const NiPoint3& position);

	const NiQuaternion& GetRespawnRotation() const { return m_respawnRot; };

	void SetRespawnRot(const NiQuaternion& rotation);

	// Whether the player's name billboard (the nameplate) shows to the other players; a GM can turn it off
	bool GetBillboardVisible() const { return m_BillboardVisible; }
	void SetBillboardVisible(bool visible);

	// The world respawn checkpoints (<res><r w x y z/>): where a death respawns in each world the player has been to
	void SetRespawnPoint(LWOMAPID map, const NiPoint3& point) { m_WorldRespawnCheckpoints[map] = point; }
	const NiPoint3& GetRespawnPoint(LWOMAPID map) const;
	bool HasBeenToWorld(LWOMAPID map) const { return m_WorldRespawnCheckpoints.contains(map); }
	const tinyxml2::XMLDocument& GetShadowedRespawnPoints() const { return m_ShadowedRespawnCheckpoints; }

	// The emotes the player unlocked (<char><ue><e id/>), in the order they were unlocked
	const std::vector<int32_t>& GetUnlockedEmotes() const { return m_UnlockedEmotes; }

	// Unlocks an emote (a mission reward, a script, a GM) and tells the client (SetEmoteLockState)
	void UnlockEmote(int32_t emoteID);

	/**
	 * Coins dropped for this player that they may still pick up.
	 */
	uint64_t GetDroppedCoins() const { return m_DroppedCoins; };

	// The player's coins (<char cc>), which the client's character component keeps too (GetCurrency / SetCurrency)
	int64_t GetCoins() const { return m_Coins; }

	// The most coins the player can hold (<char cm>): the largest int64 unless the save says otherwise, as the client
	// keeps it. Live wrote the largest int64 on every character and never sent SetMaxCurrency.
	int64_t GetMaxCoins() const { return m_MaxCoins; }

	// Sets the coins (never fewer than 0, never more than GetMaxCoins): the economy ledger records the change, the
	// client is told (SetCurrency, with where the coins came from) and a gain counts towards CurrencyCollected. As live,
	// SetCurrency carries the coins asked for even above the most the player can hold (the client stops them there
	// too), while the coins kept, the ledger and CurrencyCollected only count what fits.
	void SetCoins(int64_t coins, eLootSourceType coinSource, const CoinSource& source = {});

	// Adds coins (takes them when negative) through SetCoins: a sum past the largest int64 is the largest int64,
	// so a huge gain stops at the most the player can hold instead of wrapping around
	void AddCoins(int64_t coins, eLootSourceType coinSource, const CoinSource& source = {});

	// The SetCurrency live sent for a coin change
	static GameMessages::SetCurrency MakeSetCurrency(LWOOBJID player, int64_t coins, eLootSourceType coinSource, const CoinSource& source);

	/**
	 * The player may pick this many more coins up (the server sent the client the coins' drop). Players only.
	 */
	void RegisterCoinDrop(uint64_t count);

	/**
	 * Takes coins out of what the player may pick up. False (nothing taken) when they asked for more than was dropped
	 * for them, or are not a player.
	 */
	bool PickupCoins(uint64_t count);

	const std::array<uint64_t, 4>& GetClaimCodes() const { return m_ClaimCodes; };

	const std::map<LWOMAPID, ZoneStatistics>& GetZoneStatistics() const { return m_ZoneStatistics; };

	const std::u16string& GetLastRocketConfig() const { return m_LastRocketConfig; };

	/**
	 * Sets or clears a tooltip's "seen" bit as the client's SetTooltipFlag does (LWOCharacterComponent::SendMessage
	 * ): tooltips above 127 are ignored; setting shifts 1 left by the tooltip (nothing at 64 or more);
	 * clearing masks with ~1 shifted left by the tooltip, which also clears every lower bit. Saved as char@ttip.
	 */
	void SetTooltipFlag(int32_t tooltip, bool flag);
	uint64_t GetTooltipFlags() const { return m_TooltipFlags; }

	// WorldConfig's character_votes_per_day
	static constexpr int32_t VOTES_PER_DAY = 3;
	int32_t GetVotesLeft() const { return m_VotesLeft; }
	uint64_t GetVoteDay() const { return m_VoteDay; }

	// Every second played, the running session included (saved as <char time> + <char stime>)
	uint64_t GetTotalTimePlayed() const { return m_TotalTimePlayed; };

	// The seconds played since the character was picked on the character list (saved as <char stime>)
	uint64_t GetSessionTimePlayed() const { return m_SessionTimePlayed; };

	// When the play time was last counted (construction, then every save); tests move it back to let time pass
	void SetLastUpdateTimestamp(const time_t value) { m_LastUpdateTimestamp = value; }

	/**
	 * Character info regarding this character, including clothing styles, etc.
	 */
	Character* m_Character;

	/* Saves the provided zoneID as a visited level. Ignores InstanceID */
	void AddVisitedLevel(const LWOZONEID zoneID);
	// The levels the character has been to (map and clone, instance 0)
	const std::set<LWOZONEID>& GetVisitedLevels() const { return m_VisitedLevels; }
	/* Updates the VisitedLevels (vl) node of the charxml */
	void UpdateVisitedLevelsXml(tinyxml2::XMLElement& doc);
	/* Reads the VisitedLevels (vl) node of the charxml */
	void LoadVisitedLevelsXml(const tinyxml2::XMLElement& doc);
private:

	bool OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);

	// A client picked up dropped coins: they are added to the player's coins when they were dropped for it (only
	// handled when the player that sent it is the target)
	bool MsgPickupCurrency(GameMessages::NetGameMsgEvent<GameMessages::PickupCurrency>& event);

	// The player's coins
	bool MsgGetCurrency(GameMessages::GetCurrency& msg);
	// A script's TransferToLastNonInstance: the player goes to their last zone that was not an instance (as the
	// race and Castle Defense exits send them)
	bool MsgTransferToLastNonInstance(GameMessages::TransferToLastNonInstance& msg);

	// What the client sends for its own character: only handled for the player that sent it. A tooltip's seen bit,
	// the rocket build it carries, its zone statistics and passport statistic, the end of a celebration (the scripts
	// that asked to hear of it), a chat command, a bug or player report and the news screen's top properties.
	bool MsgSetTooltipFlag(GameMessages::NetGameMsgEvent<GameMessages::SetTooltipFlag>& event);
	bool MsgSetLastCustomBuild(GameMessages::NetGameMsgEvent<GameMessages::SetLastCustomBuild>& event);
	bool MsgModifyPlayerZoneStatistic(GameMessages::NetGameMsgEvent<GameMessages::ModifyPlayerZoneStatistic>& event);
	bool MsgUpdatePlayerStatistic(GameMessages::NetGameMsgEvent<GameMessages::UpdatePlayerStatistic>& event);
	bool MsgCelebrationCompleted(GameMessages::NetGameMsgEvent<GameMessages::CelebrationCompleted>& event);
	bool MsgParseChatMessage(GameMessages::NetGameMsgEvent<GameMessages::ParseChatMessage>& event);
	bool MsgReportBug(GameMessages::NetGameMsgEvent<GameMessages::ReportBug>& event);
	// The player's client finished loading the zone and the player: only for the player that sent it. Everything that
	// waits for the player to be there happens here, in this order.
	bool MsgPlayerLoaded(GameMessages::NetGameMsgEvent<GameMessages::PlayerLoaded>& event);
	// The character died (the client's character handles Die too): it counts in TimesSmashed
	bool MsgDie(GameMessages::NetGameMsgEvent<GameMessages::Die>& event);
	// Sends the news screen's top properties to the client at the address
	void SendHotProperties(const SystemAddress& sysAddr) const;
	bool MsgGetHotPropertyData(GameMessages::NetGameMsgEvent<GameMessages::GetHotPropertyData>& event);

	// The client's player uses an object (the message names the object): only for the player that sent it. The object
	// takes the use as a RequestUseEvent (its INTERACT trigger, its script, then its components), then the player's
	// missions to talk to or interact with it progress. The use the object receives is not handled here again.
	bool MsgRequestUse(GameMessages::NetGameMsgEvent<GameMessages::RequestUse>& event);

	// What the client's player asks of the activities: only for the player that sent it. A match to join (the
	// scripted activity of that ID takes the player) or to be ready for, the leaderboard summary of a game (sent back
	// to the player), and a state change of an activity, which the shooting galleries' scripts and the player's own
	// script hear of.
	bool MsgMatchRequest(GameMessages::NetGameMsgEvent<GameMessages::MatchRequest>& event);
	bool MsgRequestActivitySummaryLeaderboardData(GameMessages::NetGameMsgEvent<GameMessages::RequestActivitySummaryLeaderboardData>& event);
	bool MsgActivityStateChangeRequest(GameMessages::NetGameMsgEvent<GameMessages::ActivityStateChangeRequest>& event);

	// The client's player played, changed or ended a cinematic: only for the player that sent it. The scripts of every
	// scripted object hear of it with the player (OnCinematicUpdate).
	bool MsgCinematicUpdate(GameMessages::NetGameMsgEvent<GameMessages::CinematicUpdate>& event);

	// The token LOT of the faction the player joined (a server-internal question from the loot drops: false when the
	// player is in none), from the faction flags
	bool MsgGetFactionTokenType(GameMessages::GetFactionTokenType& msg);

	// The player smashed an object (SmashedObject, after the object's Die, before its loot): a target of the active
	// smashable chain (or of any chain when none is active) fills the chain's level by one smash's share and the next
	// level starts when it is full (a continuous chain stays at its last); any other smash ends the chain.
	bool MsgSmashedObject(GameMessages::SmashedObject& msg);
	// The active chain level's loot for the object the player smashed (false: no chain)
	bool MsgCheckSmashchainOverride(GameMessages::CheckSmashchainOverride& msg);
	void ResetSmashChain();

	// The smashable chain the player is climbing (none: no chain), its level, how full the level is (each smash adds
	// 1 / the level's smashCount) and the seconds the level has run (it ends at the level's timeLimit). Not saved.
	std::optional<CDSmashableChain> m_ActiveSmashChain;
	int32_t m_ActiveSmashChainLevel{};
	float m_ActiveSmashChainProgress{};
	float m_ActiveSmashChainTime{};
public:
	// The level's time limit runs out (the chain ends)
	void Run(float deltaTime) override;
	// For tests and the GM view: the active chain's id (0: none), level (from 0) and how full it is
	int32_t GetSmashChainID() const { return m_ActiveSmashChain ? m_ActiveSmashChain->id : 0; }
	int32_t GetSmashChainLevel() const { return m_ActiveSmashChainLevel; }
	float GetSmashChainProgress() const { return m_ActiveSmashChainProgress; }

	// The Headspace picker (HeadspacePicker) open for this player: the object that showed it and the maps it offered.
	// Session state only; LWOOBJID_EMPTY when none is open.
	void SetHeadspacePicker(LWOOBJID source, std::vector<LWOMAPID> maps);
	LWOOBJID GetHeadspacePickerSource() const noexcept { return m_HeadspacePickerSource; }
	const std::vector<LWOMAPID>& GetHeadspacePickerMaps() const noexcept { return m_HeadspacePickerMaps; }
private:
	LWOOBJID m_HeadspacePickerSource = LWOOBJID_EMPTY;
	std::vector<LWOMAPID> m_HeadspacePickerMaps;

	// The picker's OK or Cancel (MessageBoxRespond HomeSpaceCustomizationConfirmed), from the player that sent it to
	// themselves while a picker is open: the object that showed it acts on the answer, once
	bool MsgMessageBoxRespond(GameMessages::NetGameMsgEvent<GameMessages::MessageBoxRespond>& event);

	// Messages a client sends that nothing is done with (the leaderboard summary is only ever sent to a client)
	bool MsgSendActivitySummaryLeaderboardData(GameMessages::NetGameMsgEvent<GameMessages::SendActivitySummaryLeaderboardData>& event);
	bool MsgVerifyAck(GameMessages::NetGameMsgEvent<GameMessages::VerifyAck>& event);

	// The client's player finished loading the parts of a modular assembly (a car or rocket). Only the player that sent it
	// is heard; the server has nothing to do for it.
	bool MsgModularAssemblyNIFCompleted(GameMessages::NetGameMsgEvent<GameMessages::ModularAssemblyNIFCompleted>& event);

	// The client's player went into or out of a build mode (a modular build or the property editor), or confirmed it left
	// one. Only the player that sent them, naming themselves, is heard.
	bool MsgBuildExitConfirmation(GameMessages::NetGameMsgEvent<GameMessages::BuildExitConfirmation>& event);

	// The player gives what is in their donation inventory to the donation vendor they are using, or takes it back
	bool MsgConfirmDonationOnPlayer(GameMessages::NetGameMsgEvent<GameMessages::ConfirmDonationOnPlayer>& event);
	bool MsgCancelDonationOnPlayer(GameMessages::NetGameMsgEvent<GameMessages::CancelDonationOnPlayer>& event);

	/**
	 * The map of active venture vision effects
	 */
	std::map<std::string, uint32_t> m_ActiveVentureVisionEffects;

	/**
	 * Whether this character is racing
	 */
	bool m_IsRacing;

	/**
	 * Possessible type, used by the shooting gallery
	 */
	uint8_t m_PossessableType = 1;

	/**
	 * Universe score of the entity
	 */
	int64_t m_Uscore{};

	// The tooltips the player has seen, one bit each (char@ttip)
	uint64_t m_TooltipFlags{};

	// The votes the character has left today (char@v) and the day, in days since 1970, they were last filled up on
	// (char@vd), as LWOCharacterComponent::LoadFromSaveData reads them for GetVotesLeft
	int32_t m_VotesLeft = VOTES_PER_DAY;
	uint64_t m_VoteDay{};

	/**
	 * The lifetime reputation earned by the entity
	 */
	int64_t m_Reputation;

	/**
	 * Whether the character is landing by rocket
	 */
	bool m_IsLanding;

	/** A launchpad launched the player and its landing is still to be shown (see SetLandingPending) */
	bool m_LandingPending = false;

	/**
	 * Whether constructions say there is no world transition to show (SetKeepClientScene)
	 */
	bool m_KeepClientScene = false;

	/**
	 * The configuration of the last used rocket, essentially a string of LOTs separated by commas
	 */
	std::u16string m_LastRocketConfig;

	/**
	 * Whether the GM info has been changed
	 */
	bool m_DirtyGMInfo = false;

	/**
	 * Whether PvP is enabled for this entity
	 */
	bool m_PvpEnabled;

	/**
	 * Whether this entity is a GM
	 */
	bool m_IsGM;

	/**
	 * The current GM level of this character (anything > 0 counts as a GM)
	 */
	eGameMasterLevel m_GMLevel;

	/**
	 * Whether the client's level editor is on for the character: its editor level is not 0
	 */
	bool m_EditorEnabled{};

public:
	// editor_gm_level when the settings don't have it
	static constexpr uint32_t DEFAULT_EDITOR_GM_LEVEL = 9;

	/**
	 * A character's editor level, which is also the save's edit attribute (the client takes anything but 0 as the
	 * editor being on): the account's GM level for an account at editorGmLevel or above, 0 for everyone else
	 */
	static uint32_t EditAttribute(const eGameMasterLevel accountLevel, const uint32_t editorGmLevel) {
		// (a civilian never, whatever the setting)
		if (accountLevel == eGameMasterLevel::CIVILIAN || static_cast<uint32_t>(accountLevel) < editorGmLevel) return 0;
		return static_cast<uint32_t>(accountLevel);
	}

	// The editor level as the client is told it (construction, the save, GetEditorLevel): 0 when the editor is off
	uint8_t GetEditorLevel() const { return static_cast<uint8_t>(m_EditorLevel); }
	bool GetEditorEnabled() const { return m_EditorEnabled; }

	// Works the editor level out again from the account's GM level and editor_gm_level
	void RefreshEditorLevel();

private:

	/**
	 * The character's editor level (EditAttribute), 0 for none
	 */
	eGameMasterLevel m_EditorLevel{};

	/**
	 * Whether the currently active activity has been changed
	 */
	bool m_DirtyCurrentActivity = false;

	/**
	 * The ID of the curently active activity
	 */
	eGameActivity m_CurrentActivity;

	/**
	 * Whether the social info has been changed
	 */
	bool m_DirtySocialInfo = false;

	// Reads the character's guild from the database (on load)
	void LoadGuild();

	/**
	 * The guild this character is in
	 */
	LWOOBJID m_GuildID = LWOOBJID_EMPTY;

	/**
	 * The name of the guild this character is in
	 */
	std::u16string m_GuildName;

	/**
	 * Whether this character is a lego club member
	 */
	bool m_IsLEGOClubMember;

	/**
	 * The country code that the character is from
	 */
	int m_CountryCode;

	/**
	 * Returns whether the landing animation is enabled for a certain zone
	 * @param zoneID the zone to check for
	 * @return whether the landing animation is enabled for that zone
	 */

	/**
	 * Returns the statistics for a certain statistics ID, from a statistics string
	 * @param split the statistics string to look in
	 * @param index the statistics ID in the string
	 * @return the integer value of this statistic, parsed from the string
	 */
	static uint64_t GetStatisticFromSplit(const std::vector<std::string>& split, const uint32_t index);

	/**
	 * Gets all the statistics for a certain map, if it doesn't exist, it creates empty stats
	 * @param mapID the ID of the zone to get statistics for
	 * @return the statistics for the zone
	 */
	ZoneStatistics& GetZoneStatisticsForMap(const LWOMAPID mapID);

	/**
	 * The last time we saved this character, used to update the total time played
	 */
	time_t m_LastUpdateTimestamp;

	/**
	 * The total time the character has played, in MS
	 */
	uint64_t m_TotalTimePlayed;

	/**
	 * The part of m_TotalTimePlayed that was played in the running session, in seconds
	 */
	uint64_t m_SessionTimePlayed = 0;

	/**
	 * The total amount of currency collected by this character
	 */
	uint64_t m_CurrencyCollected;

	/**
	 * The total amount of bricks collected by this character
	 */
	int64_t m_BricksCollected;

	/**
	 * The total amount of entities smashed by this character
	 */
	uint64_t m_SmashablesSmashed;

	/**
	 * The total amount of quickbuilds completed by this character
	 */
	uint64_t m_QuickBuildsCompleted;

	/**
	 * The total amount of enemies killd by this character
	 */
	uint64_t m_EnemiesSmashed;

	/**
	 * The total amount of rockets used by this character
	 */
	uint64_t m_RocketsUsed;

	/**
	 * The total amount of missions completed by this character
	 */
	uint64_t m_MissionsCompleted;

	/**
	 * The total number of pets tamed by this character
	 */
	uint64_t m_PetsTamed;

	/**
	 * The total amount of imagination powerups collected by this character, this includes the ones in racing
	 */
	uint64_t m_ImaginationPowerUpsCollected;

	/**
	 * The total amount of life powerups collected (note: not the total amount of life gained)
	 */
	uint64_t m_LifePowerUpsCollected;

	/**
	 * The total amount of armor powerups collected (note: not the total amount of armor gained)
	 */
	uint64_t m_ArmorPowerUpsCollected;

	/**
	 * Total amount of meters traveled by this character
	 * Should be a double and then truncated so decimals can be tracked
	 */
	uint64_t m_MetersTraveled;

	// Parts of a meter not counted yet, and counted meters the client hasn't been told (TrackPositionUpdate)
	float m_MetersRemainder = 0.0f;
	uint64_t m_UnsentMeters = 0;
	float m_DrivenRemainder = 0.0f;
	uint64_t m_UnsentDriven = 0;
	float m_DrivenSinceSend = 0.0f; // seconds
	std::chrono::steady_clock::time_point m_LastDrivenUpdate{};

	/**
	 * Total amount of times this character was smashed, either by other entities or by going out of bounds
	 */
	uint64_t m_TimesSmashed;

	/**
	 * The total amount of damage inflicted on this character
	 */
	uint64_t m_TotalDamageTaken;

	/**
	 * The total amount of damage healed by this character (excludes armor polish, etc)
	 */
	uint64_t m_TotalDamageHealed;

	/**
	 * Total amount of armor repaired by this character
	 */
	uint64_t m_TotalArmorRepaired;

	/**
	 * Total amount of imagination resored by this character
	 */
	uint64_t m_TotalImaginationRestored;

	/**
	 * Total amount of imagination used by this character
	 */
	uint64_t m_TotalImaginationUsed;

	/**
	 * Amount of distance driven, mutually exclusively tracked to meters travelled based on whether the charcter
	 * is currently driving
	 */
	uint64_t m_DistanceDriven;

	/**
	 * Time airborne in a car, currently untracked.
	 * Honestly, who even cares about this.
	 */
	uint64_t m_TimeAirborneInCar;

	/**
	 * Amount of imagination powerups found on racing tracks being collected, generally triggered by scripts
	 */
	uint64_t m_RacingImaginationPowerUpsCollected;

	/**
	 * Total amount of racing imagination crates smashed, generally tracked by scripts
	 */
	uint64_t m_RacingImaginationCratesSmashed;

	/**
	 * The amount of times this character triggered a car boost
	 */
	uint64_t m_RacingCarBoostsActivated;

	/**
	 * The amount of times a car of this character was wrecked
	 */
	uint64_t m_RacingTimesWrecked;

	/**
	 * The amount of entities smashed by the character while driving
	 */
	uint64_t m_RacingSmashablesSmashed;

	/**
	 * The total amount of races completed by this character
	 */
	uint64_t m_RacesFinished;

	/**
	 * The total amount of races won by this character
	 */
	uint64_t m_FirstPlaceRaceFinishes;

	/**
	 * Special stats which are tracked per zone
	 */
	std::map<LWOMAPID, ZoneStatistics> m_ZoneStatistics{};

	/**
	 * ID of the last rocket used
	 */
	LWOOBJID m_LastRocketItemID = LWOOBJID_EMPTY;

	LWOOBJID m_CurrentInteracting = LWOOBJID_EMPTY;

	std::array<uint64_t, 4> m_ClaimCodes{};

	void AwardClaimCodes();

	SystemAddress m_SystemAddress;

	NiPoint3 m_respawnPos;

	// Whether the name billboard shows (not saved)
	bool m_BillboardVisible = true;

	// The respawn checkpoint of each world the player has been to: the last <r> of a world read wins
	std::map<LWOMAPID, NiPoint3> m_WorldRespawnCheckpoints;

	// The <r> entries a later one of the same world was read after, kept whole as read and written back before the
	// others (so the next load still takes the same one)
	tinyxml2::XMLDocument m_ShadowedRespawnCheckpoints;

	// The unlocked emotes, and the <e> entries whose id is not a number: kept as read (no value: no id) and written
	// back after the others
	std::vector<int32_t> m_UnlockedEmotes;
	std::vector<std::optional<std::string>> m_RawEmoteEntries;

	NiQuaternion m_respawnRot = QuatUtils::IDENTITY;

	uint64_t m_DroppedCoins = 0;

	// The player's coins
	int64_t m_Coins{};

	// The most coins the player can hold (<char cm>)
	int64_t m_MaxCoins = std::numeric_limits<int64_t>::max();

	std::set<LWOZONEID> m_VisitedLevels;
};

#endif // CHARACTERCOMPONENT_H

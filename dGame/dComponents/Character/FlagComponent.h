#ifndef FLAGCOMPONENT_H
#define FLAGCOMPONENT_H

#include "Component.h"
#include "eReplicaComponentType.h"

#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace GameMessages {
	struct GetFlag;
	struct SetFlag;
	struct GetObjectReportInfo;
}

#include "tinyxml2.h"

/**
 * The player's flags (58), as the client's flag component: only the player the client controls has one (the client
 * adds it with the player's other own components, not from the registry). It keeps the flags and the session-only
 * flags, loads and saves them (<flag>), answers GetFlag and the client's SetFlag. Nothing of it is sent in a
 * construction.
 */
class FlagComponent final : public Component {
public:
	static constexpr eReplicaComponentType ComponentType = eReplicaComponentType::PLAYER_FLAG;

	FlagComponent(Entity* parent, const int32_t componentID);

	// <flag>: <f id v/> is bucket id of 64 flags (bit n is flag id * 64 + n), <s si/> a session-only flag that is set
	void LoadFromSaveData(const tinyxml2::XMLDocument& doc) override;
	void WriteSaveData(tinyxml2::XMLDocument& doc) override;

	// Sets or clears a flag: a set one progresses the player's PLAYER_FLAG mission tasks, a session-only one is kept
	// until the next login only, and the client is told
	void SetFlag(uint32_t flagId, bool value);
	bool GetFlag(uint32_t flagId) const;

	// Sets the flags older saves should have had: joining a faction before the joined-a-faction flag existed
	void SetRetroactiveFlags();

	// Once the player is in the world: the Avant Gardens finish line flag of a player who finished mission 319
	void OnPlayerLoaded();

	// At the character list, before a world loads the character: the session-only flags of the last session are
	// removed from the save. Whether any was.
	static bool ClearSessionFlags(tinyxml2::XMLDocument& doc, const std::string& characterName, uint64_t characterId);

	// Whether the player has a flag set (asked by scripts and the server)
	bool MsgGetFlag(GameMessages::GetFlag& msg);

	// The client set or cleared a flag. Only for the player that sent it, and not for a flag only the server may set
	// (the client's own flag component refuses those too).
	bool MsgSetFlag(GameMessages::NetGameMsgEvent<GameMessages::SetFlag>& event);

	const std::unordered_map<uint32_t, uint64_t>& GetFlagBuckets() const { return m_PlayerFlags; }
	const std::set<uint32_t>& GetSessionFlags() const { return m_SessionFlags; }
	size_t GetRawFlagEntryCount() const { return m_RawFlagEntries.size(); }
	const tinyxml2::XMLDocument& GetKeptFlagEntries() const { return m_KeptEntries; }

private:
	bool OnGetObjectReportInfo(GameMessages::GetObjectReportInfo& reportInfo);

	// The flags by bucket of 64 (bucket id, bits)
	std::unordered_map<uint32_t, uint64_t> m_PlayerFlags;

	// The session-only flags that are set
	std::set<uint32_t> m_SessionFlags;

	// Flag entries whose id or value was not a number, kept as read (id, v) and written back unchanged
	std::vector<std::pair<std::string, std::string>> m_RawFlagEntries;

	// Entries that are neither (no id and v, no numeric si), kept whole as read and written back after the rest
	tinyxml2::XMLDocument m_KeptEntries;
};

#endif // FLAGCOMPONENT_H

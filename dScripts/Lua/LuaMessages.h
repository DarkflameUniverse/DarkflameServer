#pragma once

#include <cstdint>
#include <type_traits>
#include <vector>

#include "lua.h"
#include "MessageType/Game.h"

namespace GameMessages {
	struct GameMsg;
	struct NetGameMsg;
	struct Die;
	struct Smash;
	struct SetName;
	struct CastSkillRequest;
	struct ResetMissions;
	struct CancelMission;
	struct Resurrect;
	struct TransferToZone;
	struct NotifyPet;
	struct SetStatusImmunity;
	struct SetPosition;
	struct SetStunImmunity;
	struct SetCurrency;
	struct RemoveBuff;
	struct SetLinearVelocity;
	struct ActivityStart;
	struct RequestActivitySummaryLeaderboardData;
	template<typename Msg> struct NetGameMsgEvent;
}

/**
 * Game messages as scripts see them (glue generated from LuaMessages.json into LuaMessageGlue.inc):
 *  - a message an object hears calls the script's on<Name>(self, msg), msg being a table keyed by the original
 *    scripts' field names;
 *  - obj:<Name>{...} fills the message's struct from the table (target = obj) and sends it.
 */
namespace Lua::Messages {
	struct Callback {
		MessageType::Game id;
		// The script's function: "onTimerDone"
		const char* function;
		// Pushes the message as a table
		void (*push)(lua_State* L, const GameMessages::GameMsg& msg);
		// A request the script answers (get and callback): reads the table the callback returns back into the message
		void (*answer)(lua_State* L, int32_t table, GameMessages::GameMsg& msg) = nullptr;
	};

	struct Method {
		// The method scripts call: "PlayFXEffect"
		const char* name;
		lua_CFunction send;
	};

	// The callbacks scripts can define, one per message
	const std::vector<Callback>& GetCallbacks();
	const Callback* FindCallback(MessageType::Game id);

	// The messages scripts can send as methods of an object
	const std::vector<Method>& GetMethods();

	// The target (argument 1) of a method call; false when it isn't an object
	bool ReadTarget(lua_State* L, int64_t& target);

	// Who a network message sent from a script goes to when it names no rerouteID or ignoreID
	enum class Route : uint8_t {
		// every client
		BROADCAST,
		// only the client that owns the target: the player itself, or the possessor of a possessed object; nobody
		// for an object no client owns
		OWNER,
		// nothing on the wire: the server handles it as if sent within the server (SetFlag, RequestDie); what the
		// handlers do may send other messages
		SERVER,
	};

	// Sends a network message as obj:<Name>{...} does: rerouteID (an object) sends it to that player's client only,
	// ignoreID (an object) to every client but that player's, otherwise as route says
	void SendNetwork(lua_State* L, int32_t table, const GameMessages::NetGameMsg& msg, Route route);

	// Delivers a local message to its target's handlers
	void SendLocal(GameMessages::GameMsg& msg);

	// A request (obj:Get...{}): delivered to the target's handlers, which fill in the answer
	void SendGet(GameMessages::GameMsg& msg);

	// obj:<Name>{...}: fills msg from the table with read and sends it to obj
	template<typename Msg, typename Reader>
	int SendFromLua(lua_State* L, Msg& msg, Reader read, Route route = Route::BROADCAST, void (*server)(Msg&) = nullptr, bool thenSend = false) {
		int64_t target = 0;
		if (!ReadTarget(L, target)) return 0;
		msg.target = target;
		const int32_t table = lua_istable(L, 2) ? 2 : 0;
		if (table) read(L, table, msg);
		if (server) {
			server(msg);
			if (!thenSend) return 0;
		}
		if constexpr (std::is_base_of_v<GameMessages::NetGameMsg, Msg>) {
			if (route == Route::SERVER) {
				GameMessages::NetGameMsgEvent<Msg> event(msg);
				SendLocal(event);
			} else {
				SendNetwork(L, table, msg, route);
			}
		} else {
			SendLocal(msg);
		}
		return 0;
	}

	// obj:Die{...}: the object dies on the server (its destroyable smashes it, with the killer, kill type, death type
	// and direction), which sends Die to every client in range
	void KillFromLua(GameMessages::Die& msg);

	// obj:Smash{ killerID }: the object is smashed on the server (as killed by killerID), which tells the clients
	void SmashFromLua(GameMessages::Smash& msg);

	// obj:SetName{...}: the object keeps the name on the server (GetName answers with it, and clients that load the
	// object later get it in its construction) and every client gets SetName
	void SetNameFromLua(GameMessages::SetName& msg);

	// obj:CastSkill{...}: the object's skill component casts the skill on the server (and tells clients)
	void CastSkillFromLua(GameMessages::CastSkillRequest& msg);

	// obj:ResetMissions{ missionID }: the player's mission is reset on the server, which tells their client
	void ResetMissionsFromLua(GameMessages::ResetMissions& msg);

	// player:CancelMission{ missionID, resetCompleted }: the player's mission is dropped on the server (with its
	// completion, as the client forgets it whatever resetCompleted says) and their client gets CancelMission
	void CancelMissionFromLua(GameMessages::CancelMission& msg);

	// obj:RequestActivitySummaryLeaderboardData{...}: the leaderboard goes to the player it is for, as if that player
	// had asked: the "user" key (a DLU extension; the stock glue has none), else obj when it is a player, else target
	void RequestLeaderboardFromLua(GameMessages::RequestActivitySummaryLeaderboardData& msg);

	// obj:Resurrect{ bRezImmediately }: a dead object with a destroyable comes back (every client sees it); anything
	// else only gets the message, as the client would
	void ResurrectFromLua(GameMessages::Resurrect& msg);

	// player:TransferToZone{ zoneID, cloneID }: the player goes to that zone (the instance, spawn point and position
	// keys are not read)
	void TransferToZoneFromLua(GameMessages::TransferToZone& msg);

	// obj:ActivityStart{}: the activity is marked active; then the clients are told (rerouteID: that player's only)
	void ActivityStartFromLua(GameMessages::ActivityStart& msg);

	// obj:NotifyPet{ iPetNotificationType, ObjIDSource, ObjToNotifyPetAbout }: every client gets ClientNotifyPet from obj
	void NotifyPetFromLua(GameMessages::NotifyPet& msg);

	// obj:SetStatusImmunity{ StateChangeType, bImmuneTo... }: obj's destroyable pushes or pops those immunities (its
	// owner's client is told); nothing for an object without one
	void SetStatusImmunityFromLua(GameMessages::SetStatusImmunity& msg);

	// obj:SetPosition{ pos }: obj moves there (its physics too); every client is told unless bSetVarOnly
	void SetPositionFromLua(GameMessages::SetPosition& msg);

	// obj:SetStunImmunity{ StateChangeType, bImmuneToStun..., Caster }: obj's controllable physics pushes or pops those
	// (and tells the clients); nothing without one
	void SetStunImmunityFromLua(GameMessages::SetStunImmunity& msg);

	// player:SetCurrency{ currency, sourceType }: the player's coins become currency (their client is told)
	void SetCurrencyFromLua(GameMessages::SetCurrency& msg);
	// RemoveBuff: the object's buffs count the buff down and tell the clients
	void RemoveBuffFromLua(GameMessages::RemoveBuff& msg);

	// obj:SetLinearVelocity{ linVelocity }: obj's physics takes the velocity (every client is told)
	void SetLinearVelocityFromLua(GameMessages::SetLinearVelocity& msg);
}

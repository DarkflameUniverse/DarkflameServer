#include "LuaMessages.h"

#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GameMessages.h"
#include "LuaGlue.h"
#include "LuaObject.h"

#include "LuaMessageGlue.inc"

const Lua::Messages::Callback* Lua::Messages::FindCallback(MessageType::Game id) {
	for (const auto& callback : GetCallbacks()) {
		if (callback.id == id) return &callback;
	}
	return nullptr;
}

bool Lua::Messages::ReadTarget(lua_State* L, int64_t& target) {
	const auto id = Lua::Object::ToID(L, 1);
	if (!id) return false;
	target = *id;
	return true;
}

void Lua::Messages::SendNetwork(lua_State* L, int32_t table, const GameMessages::NetGameMsg& msg, Route route) {
	Entity* reroute = nullptr;
	Entity* ignore = nullptr;
	if (table) {
		Lua::Glue::ReadObject(L, table, "rerouteID", reroute);
		Lua::Glue::ReadObject(L, table, "ignoreID", ignore);
	}
	if (reroute) {
		// only that player's client; nothing when it isn't a player
		if (reroute->IsPlayer()) msg.SendToClient(reroute->GetSystemAddress());
		return;
	}
	if (ignore && ignore->IsPlayer()) {
		msg.BroadcastExcept(ignore->GetSystemAddress());
		return;
	}
	if (route == Route::TARGET_CLIENT) {
		auto* const target = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
		if (target && target->IsPlayer()) {
			msg.SendToClient(target->GetSystemAddress());
			return;
		}
	}
	msg.Send(UNASSIGNED_SYSTEM_ADDRESS);
}

void Lua::Messages::SendLocal(GameMessages::GameMsg& msg) {
	msg.Send();
}

void Lua::Messages::SendGet(GameMessages::GameMsg& msg) {
	auto* const target = Game::entityManager ? Game::entityManager->GetEntity(msg.target) : nullptr;
	if (target) target->HandleMsg(msg);
}

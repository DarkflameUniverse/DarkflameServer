#include "LuaScript.h"
#include "QuickBuildComponent.h"

#include <fstream>
#include <set>
#include <sstream>

#include "lauxlib.h"

#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "MovementAIComponent.h"
#include "ScriptComponent.h"
#include "eReplicaComponentType.h"
#include "LuaEngine.h"
#include "LuaGlobals.h"
#include "LuaMessages.h"
#include "LuaMissing.h"
#include "LuaLog.h"
#include "LuaObject.h"
#include "LuaScriptIndex.h"
#include "LuaVM.h"

namespace {
	bool ReadFile(const std::filesystem::path& file, std::string& out) {
		std::ifstream in(file, std::ios::binary);
		if (!in) return false;
		std::stringstream buffer;
		buffer << in.rdbuf();
		out = buffer.str();
		return true;
	}

	// The one handler every message a Lua script registers goes through
	bool MessageThunk(CppScripts::Script& script, Entity& self, GameMessages::GameMsg& msg) {
		return static_cast<LuaScript&>(script).OnMessage(self, msg);
	}

	// Registry key of the script a state belongs to
	int g_ScriptKey = 0;

	// The message a messageName names: the message whose callback is on<messageName>
	const Lua::Messages::Callback* FindByName(const std::string& messageName) {
		for (const auto& callback : Lua::Messages::GetCallbacks()) {
			if (std::string_view(callback.function).substr(2) == messageName) return &callback;
		}
		return nullptr;
	}

	// self:SendLuaNotificationRequest{ requestTarget = obj, messageName = "Name" } (request) or
	// self:SendLuaNotificationCancel{...}: from then on (or no longer) obj hearing the message calls
	// notify<Name>(self, obj, msg) in this script
	int Notification(lua_State* L, bool request) {
		auto* const script = LuaScript::FromState(L);
		auto* const self = Lua::Object::ToEntity(L, 1);
		if (!script || !self || !lua_istable(L, 2)) return 0;
		lua_getfield(L, 2, "requestTarget");
		auto* const target = Lua::Object::ToEntity(L, -1);
		lua_getfield(L, 2, "messageName");
		const char* name = lua_tostring(L, -1);
		const std::string messageName = name ? name : "";
		lua_pop(L, 2);
		const auto* const callback = FindByName(messageName);
		if (!callback) {
			static std::set<std::string> logged;
			if (logged.insert(messageName).second) LUA_LOG("Lua script %s asks about message %s, which scripts can't hear yet; ignored", script->GetScriptName().c_str(), messageName.c_str());
			return 0;
		}
		if (!target) {
			LUA_LOG("Lua script %s asks about %s on an object that doesn't exist; ignored", script->GetScriptName().c_str(), messageName.c_str());
			return 0;
		}
		if (request) target->AddNotificationRequest(self->GetObjectID(), callback->id, script);
		else target->CancelNotificationRequest(self->GetObjectID(), callback->id, script);
		return 0;
	}

	int SendLuaNotificationRequest(lua_State* L) { return Notification(L, true); }
	int SendLuaNotificationCancel(lua_State* L) { return Notification(L, false); }

	// Marks a module being loaded, to catch a module that requires itself
	int g_LoadingSentinel = 0;

	// require(name): the module path is scripts\?.lua under the resource root; a module loads once per state, kept by
	// its name as written
	int Require(lua_State* L) {
		const char* name = luaL_checkstring(L, 1);
		lua_settop(L, 1);
		lua_getfield(L, LUA_REGISTRYINDEX, "_LOADED");
		lua_getfield(L, 2, name);
		if (lua_toboolean(L, -1)) {
			if (lua_touserdata(L, -1) == &g_LoadingSentinel) return luaL_error(L, "loop or previous error loading module '%s'", name);
			return 1;
		}
		lua_pop(L, 1);

		const auto file = Lua::Engine::GetIndex().FindModule(name);
		std::string code;
		if (!file || !ReadFile(*file, code)) return luaL_error(L, "module '%s' not found", name);
		auto* const vm = Lua::VM::FromState(L);
		std::string error;
		if (!vm || !vm->Load(code, std::string(name) + ".lua", error)) return luaL_error(L, "error loading module '%s': %s", name, error.c_str());

		lua_pushlightuserdata(L, &g_LoadingSentinel);
		lua_setfield(L, 2, name);
		lua_pushstring(L, name);
		lua_call(L, 1, 1);
		if (!lua_isnil(L, -1)) lua_setfield(L, 2, name);
		lua_getfield(L, 2, name);
		if (lua_touserdata(L, -1) == &g_LoadingSentinel) {
			lua_pushboolean(L, 1);
			lua_pushvalue(L, -1);
			lua_setfield(L, 2, name);
		}
		return 1;
	}
}

LuaScript::LuaScript(std::string scriptName, std::filesystem::path file)
	: m_ScriptName(std::move(scriptName)), m_File(std::move(file)) {}

LuaScript::~LuaScript() = default;

bool LuaScript::Load() {
	m_Disabled = false;
	m_DisabledReason.clear();
	m_VM = std::make_unique<Lua::VM>(m_ScriptName);
	if (!m_VM->IsValid()) {
		Disable("load", "no Lua state");
		return false;
	}

	std::string code;
	if (!ReadFile(m_File, code)) {
		Disable("load", "can't read " + m_File.string());
		return false;
	}

	auto* const L = m_VM->State();
	try {
		lua_pushlightuserdata(L, &g_ScriptKey);
		lua_pushlightuserdata(L, this);
		lua_rawset(L, LUA_REGISTRYINDEX);
		const luaL_Reg methods[] = {
			{ "SendLuaNotificationRequest", &SendLuaNotificationRequest },
			{ "SendLuaNotificationCancel", &SendLuaNotificationCancel },
			{ nullptr, nullptr },
		};
		Lua::Object::Register(L, methods);
		Lua::Globals::Register(L);
		lua_register(L, "require", &Require);
	} catch (const std::exception& e) {
		lua_settop(L, 0);
		Disable("load", e.what());
		return false;
	}

	std::string error;
	if (!m_VM->Run(code, m_ScriptName, error)) {
		Disable("load", error);
		return false;
	}
	return true;
}

void LuaScript::Disable(const std::string& where, const std::string& error) {
	if (m_Disabled) return;
	m_Disabled = true;
	m_DisabledReason = where + ": " + error;
	Lua::Missing::NoteError(error, m_ScriptName);
	FallBack();
	LUA_LOG("Lua script %s disabled until it is reloaded (%s)", m_ScriptName.c_str(), m_DisabledReason.c_str());
}

bool LuaScript::HasFunction(const char* name) const {
	if (m_Disabled || !m_VM || !m_VM->IsValid()) return false;
	auto* const L = m_VM->State();
	lua_getglobal(L, name);
	const bool isFunction = lua_isfunction(L, -1);
	lua_pop(L, 1);
	return isFunction;
}

bool LuaScript::PushTableFunction(const std::string& table, const char* name) {
	auto* const L = m_VM->State();
	if (table.empty()) return false;
	lua_getglobal(L, table.c_str());
	if (!lua_istable(L, -1)) {
		lua_pop(L, 1);
		return false;
	}
	lua_getfield(L, -1, name);
	if (!lua_isfunction(L, -1)) {
		lua_pop(L, 2);
		return false;
	}
	lua_remove(L, -2);
	return true;
}

bool LuaScript::BeginCallback(const char* name, const Entity& self, const Lookup lookup, const std::string& table) {
	if (m_Disabled || !m_VM || !m_VM->IsValid()) return false;
	auto* const L = m_VM->State();
	m_CallBase = lua_gettop(L);
	try {
		bool found = false;
		if (lookup == Lookup::TABLE) {
			found = PushTableFunction(table, name);
		} else {
			if (lookup == Lookup::MESSAGE) {
				const auto* const component = const_cast<Entity&>(self).GetComponent<ScriptComponent>();
				const auto tables = component ? component->StateTables() : std::optional<std::pair<std::string, std::string>>{};
				if (component && !tables) {
					LUA_LOG("Call SetState to set the initial state before sending any other messages to the state machine (%s, %s)", m_ScriptName.c_str(), name);
					return false;
				}
				// The current sub-state's table, then the state's
				if (tables) found = PushTableFunction(tables->first, name) || PushTableFunction(tables->second, name);
			}
			if (!found) {
				lua_getglobal(L, name);
				found = lua_isfunction(L, -1);
				if (!found) lua_pop(L, 1);
			}
		}
		if (!found) {
			lua_settop(L, m_CallBase);
			return false;
		}
		Lua::Object::Push(L, &self);
	} catch (const std::exception& e) {
		AbortCallback(name, e.what());
		return false;
	}
	return true;
}

bool LuaScript::FinishCallback(const char* name, const Entity& self, int32_t nargs, int32_t nresults) {
	std::string error;
	if (m_VM->Call(nargs + 1, nresults, error)) return true;
	lua_settop(m_VM->State(), m_CallBase);
	Disable(std::string(name) + " (LOT " + std::to_string(self.GetLOT()) + ", object " + std::to_string(self.GetObjectID()) + ")", error);
	return false;
}

void LuaScript::EndCallback(int32_t nresults) {
	lua_settop(m_VM->State(), m_CallBase);
}

void LuaScript::AbortCallback(const char* name, const std::string& error) {
	lua_settop(m_VM->State(), m_CallBase);
	Disable(name, error);
}

void LuaScript::OnQuickBuildComplete(Entity* self, Entity* target) {
	if (!self) return;
	const auto* const quickBuild = self->GetComponent<QuickBuildComponent>();
	CallCallback("onRebuildComplete", *self, [&](lua_State* L) {
		lua_createtable(L, 0, 3);
		Lua::Object::Push(L, self);
		lua_setfield(L, -2, "rebuildID");
		if (target) {
			Lua::Object::Push(L, target);
			lua_setfield(L, -2, "userID");
		}
		lua_pushnumber(L, quickBuild ? quickBuild->GetCompleteTime() : 0.0f);
		lua_setfield(L, -2, "fDuration");
		return 1;
	}, 0, [](lua_State*) { return true; });
}

namespace {
	// A table { [key] = obj } for a callback that names one object
	auto PushOneObject(const char* key, Entity* object) {
		return [key, object](lua_State* L) {
			lua_createtable(L, 0, 1);
			if (object) {
				Lua::Object::Push(L, object);
				lua_setfield(L, -2, key);
			}
			return 1;
		};
	}
}

void LuaScript::OnPlayerResurrected(Entity* self, Entity* player) {
	if (self) CallCallback("onPlayerResurrected", *self, PushOneObject("playerID", player), 0, [](lua_State*) { return true; });
}

void LuaScript::OnZonePropertyRented(Entity* self, Entity* renter) {
	if (self) CallCallback("onZonePropertyRented", *self, PushOneObject("playerID", renter), 0, [](lua_State*) { return true; });
}

void LuaScript::OnZonePropertyEditBegin(Entity* self) {
	if (self) CallCallback("onZonePropertyEditBegin", *self, [](lua_State* L) { lua_newtable(L); return 1; }, 0, [](lua_State*) { return true; });
}

void LuaScript::OnZonePropertyEditEnd(Entity* self) {
	if (self) CallCallback("onZonePropertyEditEnd", *self, [](lua_State* L) { lua_newtable(L); return 1; }, 0, [](lua_State*) { return true; });
}

void LuaScript::OnObjectActivated(Entity* self, Entity* activator, const int32_t componentID) {
	if (!self) return;
	CallCallback("onObjectActivated", *self, [self, activator, componentID](lua_State* L) {
		lua_createtable(L, 0, 3);
		if (activator) {
			Lua::Object::Push(L, activator);
			lua_setfield(L, -2, "activatorID");
		}
		Lua::Object::Push(L, self);
		lua_setfield(L, -2, "objectActivatedID");
		lua_pushnumber(L, componentID);
		lua_setfield(L, -2, "componentID");
		return 1;
	}, 0, [](lua_State*) { return true; });
}

void LuaScript::OnObjectDeactivated(Entity* self, Entity* deactivator) {
	if (!self) return;
	CallCallback("onObjectDeactivated", *self, [self, deactivator](lua_State* L) {
		lua_createtable(L, 0, 2);
		if (deactivator) {
			Lua::Object::Push(L, deactivator);
			lua_setfield(L, -2, "deactivatorID");
		}
		Lua::Object::Push(L, self);
		lua_setfield(L, -2, "objectActivatedID");
		return 1;
	}, 0, [](lua_State*) { return true; });
}

void LuaScript::OnModularBuildExit(Entity* self, Entity* player, const bool bCompleted, const std::vector<LOT> modules) {
	if (!self) return;
	CallCallback("onModularBuildExit", *self, [player, bCompleted, &modules](lua_State* L) {
		lua_createtable(L, 0, 3);
		if (player) {
			Lua::Object::Push(L, player);
			lua_setfield(L, -2, "playerID");
		}
		lua_pushboolean(L, bCompleted);
		lua_setfield(L, -2, "bCompleted");
		lua_createtable(L, static_cast<int32_t>(modules.size()), 0);
		for (uint32_t i = 0; i < modules.size(); i++) {
			lua_pushnumber(L, modules[i]);
			lua_rawseti(L, -2, static_cast<int32_t>(i + 1));
		}
		lua_setfield(L, -2, "vLOTsUsed");
		return 1;
	}, 0, [](lua_State*) { return true; });
}

void LuaScript::OnStartup(Entity* self) {
	if (!self) return;
	CallCallback("onStartup", *self);
	// The Lua AI's waypoint events (o_WayPointEvents) run a waypoint's actions from onArrived and send
	// ContinueWaypoints, so the movement AI leaves them to it, unless the script set SuspendLuaMovementAI
	auto* const movement = self->GetComponent<MovementAIComponent>();
	if (movement && !m_Disabled) {
		movement->SetScriptRunsWaypointActions(HasFunction("WayPointEventFunc") && !self->GetVar<bool>(u"Set.SuspendLuaMovementAI"));
	}
}

void LuaScript::RegisterMessages(CppScripts::ScriptRegistrar& registrar) {
	if (m_Disabled) return;
	for (const auto& callback : Lua::Messages::GetCallbacks()) {
		if (HasFunction(callback.function)) registrar.AddThunk(callback.id, &MessageThunk);
	}
}

bool LuaScript::OnMessage(Entity& self, GameMessages::GameMsg& msg) {
	const auto* const callback = Lua::Messages::FindCallback(msg.msgId);
	if (!callback) return false;
	// A request the script answers: the table it returns (the msg it was given, as the scripts do) fills the message
	return CallCallback(callback->function, self,
		[&](lua_State* L) {
			callback->push(L, msg);
			return 1;
		},
		callback->answer ? 1 : 0, [&](lua_State* L) {
			if (callback->answer && lua_istable(L, -1)) callback->answer(L, lua_gettop(L), msg);
			return true;
		}, Lookup::MESSAGE);
}

void LuaScript::RegisterNamedMessages(const std::vector<std::string>& names, CppScripts::ScriptRegistrar& registrar) {
	for (const auto& name : names) {
		const auto* const callback = FindByName(name);
		if (!callback) {
			LUA_LOG("Attempting to register non-existent message or message that is not Lua compatible %s (%s)", name.c_str(), m_ScriptName.c_str());
			continue;
		}
		registrar.AddThunk(callback->id, &MessageThunk);
	}
}

void LuaScript::OnStateFunction(Entity& self, const std::string& table, const char* function) {
	CallCallback(function, self, [](lua_State*) { return 0; }, 0, [](lua_State*) { return true; }, Lookup::TABLE, table);
}

void LuaScript::OnNotification(Entity& self, Entity& target, GameMessages::GameMsg& msg) {
	const auto* const callback = Lua::Messages::FindCallback(msg.msgId);
	if (!callback) return;
	const std::string name = std::string("notify") + (callback->function + 2);
	CallCallback(name.c_str(), self,
		[&](lua_State* L) {
			Lua::Object::Push(L, &target);
			callback->push(L, msg);
			return 2;
		},
		0, [](lua_State*) { return true; });
}

LuaScript* LuaScript::FromState(lua_State* L) {
	lua_pushlightuserdata(L, &g_ScriptKey);
	lua_rawget(L, LUA_REGISTRYINDEX);
	auto* const script = static_cast<LuaScript*>(lua_touserdata(L, -1));
	lua_pop(L, 1);
	return script;
}

void LuaScript::FallBack() {
	auto* const cpp = CppScripts::GetCppScript(m_ScriptName);
	if (!cpp) return;
	LUA_LOG("Lua script %s is off; its C++ script runs instead", m_ScriptName.c_str());
	if (!Game::entityManager) return;
	for (auto* const entity : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::SCRIPT)) {
		auto* const component = entity->GetComponent<ScriptComponent>();
		if (!component || component->GetScript() != this) continue;
		entity->AddCallbackTimer(0, [this, entity, cpp]() { SwitchToCpp(*entity, *cpp); });
	}
}

void LuaScript::SwitchToCpp(Entity& entity, CppScripts::Script& cpp) {
	auto* const component = entity.GetComponent<ScriptComponent>();
	if (!component || component->GetScript() != this) return;
	if (const auto it = m_TimerNames.find(entity.GetObjectID()); it != m_TimerNames.end()) {
		for (const auto& name : it->second) entity.CancelTimersNamed(name);
		m_TimerNames.erase(it);
	}
	entity.CancelNotificationRequestsBy(this);
	const bool startupToCome = entity.IsScriptStartupPending();
	// The C++ script's own startup says who runs waypoint actions
	if (auto* const movement = entity.GetComponent<MovementAIComponent>()) movement->SetScriptRunsWaypointActions(false);
	component->SetScript(&cpp);
	if (!startupToCome) cpp.OnStartup(&entity);
}

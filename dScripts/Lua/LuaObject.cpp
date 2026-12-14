#include "LuaObject.h"

#include <cstdlib>
#include <ranges>
#include <set>
#include <string>

#include "lauxlib.h"

#include "Entity.h"
#include "EntityManager.h"
#include "Game.h"
#include "GeneralUtils.h"
#include "LDFFormat.h"
#include "LuaLog.h"
#include "LuaMessages.h"
#include "LuaMissing.h"
#include "LuaVM.h"
#include "InventoryMessages.h"
#include "InventoryComponent.h"
#include "RacingControlComponent.h"
#include "PhantomPhysicsComponent.h"
#include "BaseCombatAIComponent.h"
#include "ePhysicsEffectType.h"
#include "EffectsMessages.h"
#include "Amf3.h"
#include "eReplicaComponentType.h"
#include "LuaGlue.h"
#include "Loot.h"
#include "PropertyManagementComponent.h"
#include "ObjectIDManager.h"
#include "QuickBuildComponent.h"
#include "HolidayEvents.h"
#include "CharacterComponent.h"
#include "ModelComponent.h"
#include "PossessorComponent.h"
#include "Inventory.h"
#include "eInventoryType.h"
#include "DestroyableComponent.h"
#include "GameMessages.h"
#include "ActivityComponent.h"
#include "MissionComponent.h"

namespace {
	const char* const PROXY_TYPE = "dlu.object";

	struct Proxy {
		LWOOBJID id;
	};

	Proxy* CheckProxy(lua_State* L, int32_t index) {
		return static_cast<Proxy*>(luaL_checkudata(L, index, PROXY_TYPE));
	}

	Proxy* TestProxy(lua_State* L, int32_t index) {
		auto* const p = lua_touserdata(L, index);
		if (!p || !lua_getmetatable(L, index)) return nullptr;
		lua_getfield(L, LUA_REGISTRYINDEX, PROXY_TYPE);
		const bool same = lua_rawequal(L, -1, -2);
		lua_pop(L, 2);
		return same ? static_cast<Proxy*>(p) : nullptr;
	}

	std::u16string CheckVarName(lua_State* L, int32_t index) {
		// a number key is turned into text, as a string key
		if (!lua_isstring(L, index)) luaL_argerror(L, index, "var name expected");
		return GeneralUtils::UTF8ToUTF16(lua_tostring(L, index));
	}

	// self:GetID(): the ID as text, so it never loses digits in a float
	int MethodGetID(lua_State* L) {
		const auto* const proxy = CheckProxy(L, 1);
		const auto text = std::to_string(proxy->id);
		lua_pushlstring(L, text.data(), text.size());
		return 1;
	}

	int MethodExists(lua_State* L) {
		const auto* const proxy = CheckProxy(L, 1);
		lua_pushboolean(L, Game::entityManager && Game::entityManager->GetEntity(proxy->id) != nullptr);
		return 1;
	}

	int MethodGetVar(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity || lua_isnoneornil(L, 2)) {
			lua_pushnil(L);
			return 1;
		}
		Lua::Object::PushVar(L, *entity, CheckVarName(L, 2));
		return 1;
	}

	int MethodSetVar(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity) return 0;
		const auto name = CheckVarName(L, 2);
		lua_settop(L, 3);
		Lua::Object::SetVar(L, *entity, name, 3);
		return 0;
	}

	// self:SetNetworkVar(name, value): stored with SetVar's typing in the object's network vars (apart from its own
	// vars) and sent to every client that has the object; late joiners get them with the object
	int MethodSetNetworkVar(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity) return 0;
		const auto name = CheckVarName(L, 2);
		lua_settop(L, 3);
		Lua::Object::SetNetworkVar(L, *entity, name, 3);
		return 0;
	}

	int MethodGetNetworkVar(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity || lua_isnoneornil(L, 2)) {
			lua_pushnil(L);
			return 1;
		}
		Lua::Object::PushNetworkVar(L, *entity, CheckVarName(L, 2));
		return 1;
	}

	int MethodDeleteVar(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		if (entity) entity->RemoveVar(CheckVarName(L, 2));
		return 0;
	}

	// A method the server doesn't have: logged once per name, returns nil
	// self:GetLOT().objtemplate: the object's template (LOT); nil for an object that is gone
	int MethodGetLOT(lua_State* L) {
		CheckProxy(L, 1);
		const auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity) return 0;
		lua_createtable(L, 0, 1);
		lua_pushnumber(L, static_cast<lua_Number>(entity->GetLOT()));
		lua_setfield(L, -2, "objtemplate");
		return 1;
	}

	// self:GetRotation(): the object's rotation as { x, y, z, w }; nil for an object that is gone
	int MethodGetRotation(lua_State* L) {
		CheckProxy(L, 1);
		const auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity) return 0;
		const auto& rotation = entity->GetRotation();
		lua_createtable(L, 0, 4);
		lua_pushnumber(L, rotation.x);
		lua_setfield(L, -2, "x");
		lua_pushnumber(L, rotation.y);
		lua_setfield(L, -2, "y");
		lua_pushnumber(L, rotation.z);
		lua_setfield(L, -2, "z");
		lua_pushnumber(L, rotation.w);
		lua_setfield(L, -2, "w");
		return 1;
	}

	// obj:DropLoot{ owner, sourceObj, lootID, itemTemplate, iCurrency, bUsePosition, spawnPosition, finalPosition }:
	// a server-only message. The owner's server side remembers the drop under lootID (a fresh one when none is given)
	// so its pickup is honoured, and the owner's client gets DropClientLoot. Without bUsePosition the loot comes out
	// of sourceObj (obj when not given) and lands a little way off.
	// obj:RebuildReset{ bFail }: obj's quick build goes back to its start (a message with no network ID, so a fixed
	// method); nothing for an object without one
	int MethodRebuildReset(lua_State* L) {
		const auto* const proxy = CheckProxy(L, 1);
		bool fail = false;
		if (lua_istable(L, 2)) Lua::Glue::Read(L, 2, "bFail", fail);
		auto* const entity = Game::entityManager ? Game::entityManager->GetEntity(proxy->id) : nullptr;
		auto* const quickBuild = entity ? entity->GetComponent<QuickBuildComponent>() : nullptr;
		if (quickBuild) quickBuild->ResetQuickBuild(fail);
		return 0;
	}

	// obj:DropItems{ owner, itemTemplate, iAmount, iLootMatrixID, bUseTeam, bFreeForAll, sourceObj }: a server-only
	// message without a network ID: iAmount of itemTemplate (or a roll of the loot matrix when iLootMatrixID is set)
	// drops for the owner (their team's turn when bUseTeam) out of sourceObj (obj when not given)
	int MethodDropItems(lua_State* L) {
		const auto* const proxy = CheckProxy(L, 1);
		luaL_checktype(L, 2, LUA_TTABLE);
		if (!Game::entityManager) return 0;
		LWOOBJID owner = LWOOBJID_EMPTY;
		LWOOBJID source = proxy->id;
		int32_t item = LOT_NULL;
		int32_t amount = 1;
		int32_t matrix = -1;
		bool useTeam = false;
		bool freeForAll = false;
		Lua::Glue::ReadObject(L, 2, "owner", owner);
		Lua::Glue::ReadObject(L, 2, "sourceObj", source);
		Lua::Glue::Read(L, 2, "itemTemplate", item);
		Lua::Glue::Read(L, 2, "iAmount", amount);
		Lua::Glue::Read(L, 2, "iLootMatrixID", matrix);
		Lua::Glue::Read(L, 2, "bUseTeam", useTeam);
		Lua::Glue::Read(L, 2, "bFreeForAll", freeForAll);
		auto* const ownerEntity = Game::entityManager->GetEntity(owner);
		if (!ownerEntity) return 0;
		if (matrix >= 0) {
			Loot::DropLoot(ownerEntity, source, static_cast<uint32_t>(matrix), 0, 0);
			return 0;
		}
		if (item == LOT_NULL || item == 0) return 0;
		const auto* const sourceEntity = Game::entityManager->GetEntity(source);
		for (int32_t i = 0; i < amount; i++) {
			GameMessages::DropClientLoot loot;
			loot.sourceID = source;
			loot.item = item;
			loot.count = 1;
			loot.spawnPos = sourceEntity ? sourceEntity->GetPosition() : ownerEntity->GetPosition();
			Loot::DropItem(*ownerEntity, loot, useTeam, freeForAll);
		}
		return 0;
	}

	int MethodDropLoot(lua_State* L) {
		const auto* const proxy = CheckProxy(L, 1);
		luaL_checktype(L, 2, LUA_TTABLE);
		if (!Game::entityManager) return 0;
		LWOOBJID owner = LWOOBJID_EMPTY;
		LWOOBJID source = proxy->id;
		LWOOBJID lootID = LWOOBJID_EMPTY;
		int32_t item = LOT_NULL;
		int32_t currency = 0;
		bool usePosition = false;
		NiPoint3 spawnPosition{};
		NiPoint3 finalPosition{};
		Lua::Glue::ReadObject(L, 2, "owner", owner);
		Lua::Glue::ReadObject(L, 2, "sourceObj", source);
		Lua::Glue::ReadObject(L, 2, "lootID", lootID);
		Lua::Glue::Read(L, 2, "itemTemplate", item);
		Lua::Glue::Read(L, 2, "iCurrency", currency);
		Lua::Glue::Read(L, 2, "bUsePosition", usePosition);
		Lua::Glue::Read(L, 2, "spawnPosition", spawnPosition);
		Lua::Glue::Read(L, 2, "finalPosition", finalPosition);
		auto* const ownerEntity = Game::entityManager->GetEntity(owner);
		if (!ownerEntity || ((item == LOT_NULL || item == 0) && currency <= 0)) return 0;

		GameMessages::DropClientLoot loot;
		loot.target = owner;
		loot.ownerID = owner;
		loot.sourceID = source;
		loot.item = item == 0 ? LOT_NULL : item;
		loot.currency = currency;
		loot.count = loot.item != LOT_NULL ? 1 : 0;
		loot.lootID = lootID != LWOOBJID_EMPTY ? lootID : ObjectIDManager::GenerateObjectID();
		if (usePosition) {
			loot.bUsePosition = true;
			loot.spawnPos = spawnPosition;
			loot.finalPosition = finalPosition;
		} else {
			const auto* const sourceEntity = Game::entityManager->GetEntity(source);
			loot.spawnPos = sourceEntity ? sourceEntity->GetPosition() : ownerEntity->GetPosition();
			Loot::SetDropPositions(loot, sourceEntity && sourceEntity->IsPlayer(), GeneralUtils::GenerateRandomNumber<float>(0.0f, 6.28318531f));
		}
		GameMessages::DeliverLocally(loot);
		loot.Send(ownerEntity->GetSystemAddress());
		return 0;
	}

	// obj:PropertyGetState{}: a server-only message to a property plaque: the zone's property { propertyID, ownerID,
	// rented } (IDs nil when there is none)
	// GetStoredConfigData{ optionalKey }: configData is a table of the object's stored config (its creation config,
	// not its SetVar vars), by name; with optionalKey only that one (an empty table when the object has none of it)
	int MethodGetStoredConfigData(lua_State* L) {
		CheckProxy(L, 1);
		const auto* const entity = Lua::Object::ToEntity(L, 1);
		std::string key;
		if (lua_istable(L, 2)) Lua::Glue::Read(L, 2, "optionalKey", key);
		lua_createtable(L, 0, 1);
		lua_newtable(L);
		if (entity) {
			const auto& vars = entity->GetStoredConfig().values;
			if (!key.empty()) {
				const auto name = GeneralUtils::UTF8ToUTF16(key);
				if (vars.contains(name)) {
					Lua::Object::PushVarIn(L, vars, name);
					lua_setfield(L, -2, key.c_str());
				}
			} else {
				for (const auto& [name, value] : vars) {
					const auto text = GeneralUtils::UTF16ToWTF8(name);
					lua_pushlstring(L, text.data(), text.size());
					Lua::Object::PushVarIn(L, vars, name);
					lua_settable(L, -3);
				}
			}
		}
		lua_setfield(L, -2, "configData");
		return 1;
	}

	// item:UnEquipItem{ bImmediate }: the item's owner unequips it (UnEquipInventory within the server); bImmediate is
	// not read
	int MethodUnEquipItem(lua_State* L) {
		const auto* const proxy = CheckProxy(L, 1);
		if (!Game::entityManager) return 0;
		for (auto* const owner : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::INVENTORY)) {
			auto* const inventory = owner->GetComponent<InventoryComponent>();
			if (!inventory || !inventory->FindItemById(proxy->id)) continue;
			GameMessages::NetGameMsgEvent<GameMessages::UnEquipInventory> event;
			event.msg.target = owner->GetObjectID();
			event.msg.itemToUnequip = proxy->id;
			event.target = owner->GetObjectID();
			owner->HandleMsg(event);
			break;
		}
		return 0;
	}

	// racer:VehicleGetCurrentLap(): uiCurLap is the lap the player (or their car) is on in this world's race, from 1;
	// 0 when they are not racing
	int MethodVehicleGetCurrentLap(lua_State* L) {
		const auto* const proxy = CheckProxy(L, 1);
		uint32_t lap = 0;
		if (Game::entityManager) {
			for (auto* const entity : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::RACING_CONTROL)) {
				const auto* const race = entity->GetComponent<RacingControlComponent>();
				if (race && (lap = race->GetCurrentLap(proxy->id)) != 0) break;
			}
		}
		lua_createtable(L, 0, 1);
		lua_pushnumber(L, static_cast<lua_Number>(lap));
		lua_setfield(L, -2, "uiCurLap");
		return 1;
	}

	// One UI argument: a string, a bool, a number (a double) or an object (its ID as text, as the server's own UI
	// messages send IDs); anything else is left out
	void InsertUIArg(lua_State* L, AMFArrayValue& args, const std::string& name, const int32_t index) {
		switch (lua_type(L, index)) {
		case LUA_TSTRING: args.Insert(name, std::string(lua_tostring(L, index))); break;
		case LUA_TBOOLEAN: args.Insert(name, lua_toboolean(L, index) != 0); break;
		case LUA_TNUMBER: args.Insert(name, static_cast<double>(lua_tonumber(L, index))); break;
		case LUA_TUSERDATA:
			if (const auto* const object = TestProxy(L, index)) args.Insert(name, std::to_string(object->id));
			break;
		default: break;
		}
	}

	// player:UIMessageServerToSingleClient{ strMessageName, args = { { name, value }, ... } } to that player's own
	// client
	int MethodUIMessageServerToSingleClient(lua_State* L) {
		CheckProxy(L, 1);
		luaL_checktype(L, 2, LUA_TTABLE);
		const auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity || entity->GetSystemAddress() == UNASSIGNED_SYSTEM_ADDRESS) return 0;
		GameMessages::UIMessageServerToSingleClient ui;
		ui.target = entity->GetObjectID();
		Lua::Glue::Read(L, 2, "strMessageName", ui.strMessageName);
		lua_getfield(L, 2, "args");
		if (lua_istable(L, -1)) {
			const int32_t list = lua_gettop(L);
			lua_pushnil(L);
			while (lua_next(L, list) != 0) {
				if (lua_istable(L, -1)) {
					lua_rawgeti(L, -1, 1);
					const char* const key = lua_tostring(L, -1);
					const std::string name = key ? key : "";
					lua_pop(L, 1);
					lua_rawgeti(L, -1, 2);
					if (!name.empty()) InsertUIArg(L, ui.args, name, lua_gettop(L));
					lua_pop(L, 1);
				} else if (lua_type(L, -2) == LUA_TSTRING) {
					InsertUIArg(L, ui.args, lua_tostring(L, -2), lua_gettop(L));
				}
				lua_pop(L, 1);
			}
		}
		lua_pop(L, 1);
		ui.SendToClient(entity->GetSystemAddress());
		return 0;
	}

	// SetPhysicsVolumeEffect{ EffectType, amount, direction, activateNow, DistanceBasedEffect, MinDistance, MaxDistance }:
	// the phantom's effect, sent to the clients with its next serialization
	int MethodSetPhysicsVolumeEffect(lua_State* L) {
		CheckProxy(L, 1);
		luaL_checktype(L, 2, LUA_TTABLE);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		auto* const phantom = entity ? entity->GetComponent<PhantomPhysicsComponent>() : nullptr;
		if (!phantom) return 0;
		ePhysicsEffectType type = ePhysicsEffectType::PUSH;
		lua_getfield(L, 2, "EffectType");
		if (lua_type(L, -1) == LUA_TSTRING) type = PhantomPhysicsComponent::EffectTypeFromName(lua_tostring(L, -1));
		else if (lua_type(L, -1) == LUA_TNUMBER) type = static_cast<ePhysicsEffectType>(static_cast<uint32_t>(lua_tonumber(L, -1)));
		lua_pop(L, 1);
		float amount = 0.0f;
		NiPoint3 direction = NiPoint3Constant::ZERO;
		bool activate = true;
		bool distanceBased = false;
		float minDistance = 1.0f;
		float maxDistance = 20.0f;
		Lua::Glue::Read(L, 2, "amount", amount);
		Lua::Glue::Read(L, 2, "direction", direction);
		Lua::Glue::Read(L, 2, "activateNow", activate);
		Lua::Glue::Read(L, 2, "DistanceBasedEffect", distanceBased);
		Lua::Glue::Read(L, 2, "MinDistance", minDistance);
		Lua::Glue::Read(L, 2, "MaxDistance", maxDistance);
		phantom->SetVolumeEffect(type, amount, direction, activate, distanceBased, minDistance, maxDistance);
		Game::entityManager->SerializeEntity(entity);
		return 0;
	}

	// object:RemoveFromAllThreatLists(): no combat AI keeps a threat from the object
	int MethodRemoveFromAllThreatLists(lua_State* L) {
		const auto* const proxy = CheckProxy(L, 1);
		BaseCombatAIComponent::RemoveFromAllThreatLists(proxy->id);
		return 0;
	}

	// SetPhysicsVolumeEffectStatus{ bActive }: the phantom's effect on or off, sent with its next serialization
	int MethodSetPhysicsVolumeEffectStatus(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		auto* const phantom = entity ? entity->GetComponent<PhantomPhysicsComponent>() : nullptr;
		if (!phantom) return 0;
		bool active = false;
		if (lua_istable(L, 2)) Lua::Glue::Read(L, 2, "bActive", active);
		phantom->SetPhysicsEffectActive(active);
		Game::entityManager->SerializeEntity(entity);
		return 0;
	}

	// GetHolidayEvent{ eventToCheck }: isValid when that holiday event runs on this server
	int MethodGetHolidayEvent(lua_State* L) {
		CheckProxy(L, 1);
		std::string name;
		if (lua_istable(L, 2)) Lua::Glue::Read(L, 2, "eventToCheck", name);
		lua_createtable(L, 0, 1);
		lua_pushboolean(L, !name.empty() && HolidayEvents::IsActive(name));
		lua_setfield(L, -2, "isValid");
		return 1;
	}

	// ConfigureRacingControl{ parameters = { { key, value }, ... } }: the race settings to the object's racing control.
	// Text is kept as wide text, a whole number as an int32, a fraction as a float and a bool as a bool, as the race
	// settings are read
	int MethodConfigureRacingControl(lua_State* L) {
		CheckProxy(L, 1);
		luaL_checktype(L, 2, LUA_TTABLE);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity) return 0;
		GameMessages::ConfigureRacingControl config;
		config.target = entity->GetObjectID();
		lua_getfield(L, 2, "parameters");
		if (lua_istable(L, -1)) {
			const int32_t list = lua_gettop(L);
			const auto count = static_cast<int32_t>(lua_objlen(L, list));
			for (int32_t i = 1; i <= count; i++) {
				lua_rawgeti(L, list, i);
				if (lua_istable(L, -1)) {
					lua_rawgeti(L, -1, 1);
					lua_rawgeti(L, -2, 2);
					const char* const key = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : nullptr;
					if (key) {
						const auto name = GeneralUtils::UTF8ToUTF16(key);
						switch (lua_type(L, -1)) {
						case LUA_TSTRING: config.racingSettings.Insert<std::u16string>(name, GeneralUtils::UTF8ToUTF16(lua_tostring(L, -1))); break;
						case LUA_TBOOLEAN: config.racingSettings.Insert<bool>(name, lua_toboolean(L, -1) != 0); break;
						case LUA_TNUMBER: {
							const lua_Number number = lua_tonumber(L, -1);
							const auto whole = static_cast<int32_t>(number);
							if (static_cast<lua_Number>(whole) == number) config.racingSettings.Insert<int32_t>(name, whole);
							else config.racingSettings.Insert<float>(name, static_cast<float>(number));
							break;
						}
						default: break;
						}
					}
					lua_pop(L, 2);
				}
				lua_pop(L, 1);
			}
		}
		lua_pop(L, 1);
		entity->HandleMsg(config);
		return 0;
	}

	// RotateObject{ rotation }: turns the object by those angles (radians about x, y and z) from where it faces now, sent
	// with its next serialization
	int MethodRotateObject(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity || !lua_istable(L, 2)) return 0;
		NiPoint3 turn = NiPoint3Constant::ZERO;
		Lua::Glue::Read(L, 2, "rotation", turn);
		entity->SetRotation(QuatUtils::FromEuler(QuatUtils::Euler(entity->GetRotation()) + turn));
		Game::entityManager->SerializeEntity(entity);
		return 0;
	}

	// SetParentObj{ objIDParent, bSetToSelf }: the object's parent (GetParentObj; the new parent hears ChildLoaded),
	// and who it works for (what it kills counts for its parent). bSetToSelf, or no parent: its own parent again. The
	// clients get the parent from the object's next serialization (its parent/child block), as they would from 609.
	int MethodSetParentObj(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity) return 0;
		LWOOBJID parent = LWOOBJID_EMPTY;
		bool toSelf = false;
		if (lua_istable(L, 2)) {
			Lua::Glue::ReadObject(L, 2, "objIDParent", parent);
			Lua::Glue::Read(L, 2, "bSetToSelf", toSelf);
		}
		const bool ownParent = toSelf || parent == LWOOBJID_EMPTY || parent == entity->GetObjectID();
		entity->SetOwnerOverride(ownParent ? LWOOBJID_EMPTY : parent);
		entity->SetParentObj(ownParent || !Game::entityManager ? nullptr : Game::entityManager->GetEntity(parent));
		Game::entityManager->SerializeEntity(entity);
		return 0;
	}

	// RollCurrency{ iTable, iLevel }: iCurrency, a roll of that CurrencyTable index's coin range at that level (0 when
	// it has no row)
	int MethodRollCurrency(lua_State* L) {
		CheckProxy(L, 1);
		int32_t table = 0;
		int32_t level = 0;
		if (lua_istable(L, 2)) {
			Lua::Glue::Read(L, 2, "iTable", table);
			Lua::Glue::Read(L, 2, "iLevel", level);
		}
		const auto [minCoins, maxCoins] = Loot::GetCurrencyRange(static_cast<uint32_t>(table), static_cast<uint32_t>(level));
		const uint32_t coins = maxCoins > minCoins ? GeneralUtils::GenerateRandomNumber<uint32_t>(minCoins, maxCoins) : minCoins;
		lua_createtable(L, 0, 1);
		lua_pushnumber(L, coins);
		lua_setfield(L, -2, "iCurrency");
		return 1;
	}

	// DropCurrency{ owner, iAmount }: iAmount coins drop out of the object for the owner (and their team), as loot
	// does
	int MethodDropCurrency(lua_State* L) {
		const auto* const proxy = CheckProxy(L, 1);
		luaL_checktype(L, 2, LUA_TTABLE);
		if (!Game::entityManager) return 0;
		LWOOBJID owner = LWOOBJID_EMPTY;
		int32_t amount = 1;
		Lua::Glue::ReadObject(L, 2, "owner", owner);
		Lua::Glue::Read(L, 2, "iAmount", amount);
		auto* const ownerEntity = Game::entityManager->GetEntity(owner);
		if (!ownerEntity || amount <= 0) return 0;
		Loot::DropLoot(ownerEntity, proxy->id, 0, static_cast<uint32_t>(amount), static_cast<uint32_t>(amount));
		return 0;
	}

	// player:GetLocationsVisited(): locations, the map IDs the character has been to; ownedProperties is left empty
	int MethodGetLocationsVisited(lua_State* L) {
		CheckProxy(L, 1);
		const auto* const entity = Lua::Object::ToEntity(L, 1);
		const auto* const character = entity ? entity->GetComponent<CharacterComponent>() : nullptr;
		lua_createtable(L, 0, 2);
		lua_newtable(L);
		if (character) {
			std::set<LWOMAPID> maps;
			for (const auto& zone : character->GetVisitedLevels()) maps.insert(zone.GetMapID());
			int32_t i = 1;
			for (const auto map : maps) {
				lua_pushnumber(L, map);
				lua_rawseti(L, -2, i++);
			}
		}
		lua_setfield(L, -2, "locations");
		lua_newtable(L);
		lua_setfield(L, -2, "ownedProperties");
		return 1;
	}

	// ModifyImagination{ amount }: the object's imagination changes by amount, kept between 0 and its maximum
	int MethodModifyImagination(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		auto* const destroyable = entity ? entity->GetComponent<DestroyableComponent>() : nullptr;
		if (!destroyable || !lua_istable(L, 2)) return 0;
		int32_t amount = 0;
		Lua::Glue::Read(L, 2, "amount", amount);
		destroyable->Imagine(amount);
		Game::entityManager->SerializeEntity(entity);
		return 0;
	}

	// GetParallelPosition{ referenceObject, offset }: newPosition, the reference object's position (the object's own
	// when not given) moved by offset in its frame: x to its right, y up, z forward
	int MethodGetParallelPosition(lua_State* L) {
		CheckProxy(L, 1);
		const Entity* reference = Lua::Object::ToEntity(L, 1);
		NiPoint3 offset = NiPoint3Constant::ZERO;
		if (lua_istable(L, 2)) {
			Entity* given = nullptr;
			Lua::Glue::ReadObject(L, 2, "referenceObject", given);
			if (given) reference = given;
			Lua::Glue::Read(L, 2, "offset", offset);
		}
		NiPoint3 position = NiPoint3Constant::ZERO;
		if (reference) {
			const auto rotation = reference->GetRotation();
			position = reference->GetPosition() + NiPoint3(QuatUtils::Right(rotation)) * offset.x + NiPoint3(QuatUtils::Up(rotation)) * offset.y +
				NiPoint3(QuatUtils::Forward(rotation)) * offset.z;
		}
		lua_createtable(L, 0, 1);
		Lua::Glue::Push(L, position);
		lua_setfield(L, -2, "newPosition");
		return 1;
	}

	// ChatMessageForZone{ strMessage, senderID }: every behavior model in the world hears it as chat (what their
	// "on chat message" blocks wait for)
	int MethodChatMessageForZone(lua_State* L) {
		CheckProxy(L, 1);
		if (!Game::entityManager || !lua_istable(L, 2)) return 0;
		std::string message;
		LWOOBJID sender = LWOOBJID_EMPTY;
		Lua::Glue::Read(L, 2, "strMessage", message);
		Lua::Glue::ReadObject(L, 2, "senderID", sender);
		for (auto* const model : Game::entityManager->GetEntitiesByComponent(eReplicaComponentType::MODEL)) {
			if (auto* const modelComponent = model->GetComponent<ModelComponent>()) modelComponent->OnChatMessageReceived(message, sender);
		}
		return 0;
	}

	// IsObjectSmashable(): smashable and lootmatrix, from the object's destroyable (false and 0 without one)
	int MethodIsObjectSmashable(lua_State* L) {
		CheckProxy(L, 1);
		const auto* const entity = Lua::Object::ToEntity(L, 1);
		const auto* const destroyable = entity ? entity->GetComponent<DestroyableComponent>() : nullptr;
		lua_createtable(L, 0, 2);
		lua_pushboolean(L, destroyable && destroyable->GetIsSmashable());
		lua_setfield(L, -2, "smashable");
		lua_pushnumber(L, destroyable ? destroyable->GetLootMatrixID() : 0);
		lua_setfield(L, -2, "lootmatrix");
		return 1;
	}

	// player:ClearInventory{ which }: every item in that inventory is deleted ("brick": the bricks, otherwise an
	// inventory type's name such as "models")
	int MethodClearInventory(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		auto* const inventoryComponent = entity ? entity->GetComponent<InventoryComponent>() : nullptr;
		if (!inventoryComponent || !lua_istable(L, 2)) return 0;
		std::string which;
		Lua::Glue::Read(L, 2, "which", which);
		for (auto& c : which) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
		if (which == "BRICK") which = "BRICKS";
		for (uint32_t i = 0; i < eInventoryType::INVALID; i++) {
			const auto type = static_cast<eInventoryType>(i);
			const char* const name = InventoryType::InventoryTypeToString(type);
			if (!name || which != name) continue;
			if (auto* const inventory = inventoryComponent->GetInventory(type)) inventory->DeleteAllItems();
			break;
		}
		return 0;
	}

	// player:GetPossessedObject(): possessedObject, what the player rides (nil when nothing)
	int MethodGetPossessedObject(lua_State* L) {
		CheckProxy(L, 1);
		const auto* const entity = Lua::Object::ToEntity(L, 1);
		const auto* const possessor = entity ? entity->GetComponent<PossessorComponent>() : nullptr;
		lua_createtable(L, 0, 1);
		Lua::Glue::PushObject(L, possessor ? possessor->GetPossessable() : LWOOBJID_EMPTY);
		lua_setfield(L, -2, "possessedObject");
		return 1;
	}

	// player:PossessObject{ objToPossess }: the player mounts it, unless they already ride it (bImmediate not read)
	int MethodPossessObject(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		auto* const possessor = entity ? entity->GetComponent<PossessorComponent>() : nullptr;
		if (!possessor || !lua_istable(L, 2)) return 0;
		Entity* mount = nullptr;
		Lua::Glue::ReadObject(L, 2, "objToPossess", mount);
		if (!mount || possessor->GetPossessable() == mount->GetObjectID()) return 0;
		possessor->Mount(mount);
		return 0;
	}

	// player:CompleteMission{ missionID, bShouldGiveRewards = true }: the mission is completed (accepted first when the
	// player doesn't have it), with or without its rewards
	int MethodCompleteMission(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		auto* const missions = entity ? entity->GetComponent<MissionComponent>() : nullptr;
		if (!missions || !lua_istable(L, 2)) return 0;
		int32_t missionID = 0;
		bool giveRewards = true;
		Lua::Glue::Read(L, 2, "missionID", missionID);
		Lua::Glue::Read(L, 2, "bShouldGiveRewards", giveRewards);
		if (missionID > 0) missions->CompleteMission(static_cast<uint32_t>(missionID), false, giveRewards);
		return 0;
	}

	// self:CompleteActivity{ userID }: the activity's completion events for the user, or for every user in it
	// when userID is left out (onDoCompleteActivityEvents, the rating, the leaderboard, onActivityLeaderboardUpdated)
	int MethodCompleteActivity(lua_State* L) {
		CheckProxy(L, 1);
		auto* const entity = Lua::Object::ToEntity(L, 1);
		if (!entity) return 0;
		LWOOBJID userID = LWOOBJID_EMPTY;
		if (lua_istable(L, 2)) Lua::Glue::ReadObject(L, 2, "userID", userID);
		for (const auto& component : entity->GetComponents() | std::views::values) {
			auto* const activity = dynamic_cast<ActivityComponent*>(component);
			if (!activity || dynamic_cast<QuickBuildComponent*>(component)) continue;
			activity->CompleteActivity(userID);
			break;
		}
		return 0;
	}

	int MethodPropertyGetState(lua_State* L) {
		CheckProxy(L, 1);
		const auto* const property = PropertyManagementComponent::Instance();
		const auto owner = property ? property->GetOwnerId() : LWOOBJID_EMPTY;
		lua_createtable(L, 0, 3);
		Lua::Glue::PushObject(L, property ? property->GetId() : LWOOBJID_EMPTY);
		lua_setfield(L, -2, "propertyID");
		Lua::Glue::PushObject(L, owner);
		lua_setfield(L, -2, "ownerID");
		lua_pushboolean(L, owner != LWOOBJID_EMPTY);
		lua_setfield(L, -2, "rented");
		return 1;
	}

	int UnknownMethod(lua_State* L) {
		static std::set<std::string> logged;
		const char* name = lua_tostring(L, lua_upvalueindex(1));
		if (!name) return 0;
		if (logged.insert(name).second) LUA_LOG("Lua scripts call %s, which the server doesn't have yet; it returns nil", name);
		const auto* const vm = Lua::VM::FromState(L);
		Lua::Missing::Note("method", name, vm ? vm->GetName() : "");
		return 0;
	}

	// proxy.Name: a method, or the stand-in for one the server doesn't have
	int Index(lua_State* L) {
		lua_pushvalue(L, 2);
		lua_rawget(L, lua_upvalueindex(1));
		if (!lua_isnil(L, -1) || lua_type(L, 2) != LUA_TSTRING) return 1;
		lua_pop(L, 1);
		lua_pushvalue(L, 2);
		lua_pushcclosure(L, &UnknownMethod, 1);
		return 1;
	}

	int Equal(lua_State* L) {
		const auto* const a = TestProxy(L, 1);
		const auto* const b = TestProxy(L, 2);
		lua_pushboolean(L, a && b && a->id == b->id);
		return 1;
	}

	int ToString(lua_State* L) {
		const auto* const proxy = CheckProxy(L, 1);
		const auto text = "object " + std::to_string(proxy->id);
		lua_pushlstring(L, text.data(), text.size());
		return 1;
	}

	// "1", "-2", "2.5": a sub-key of a flattened table that reads back as a number key
	bool IsNumberKey(const std::string& key) {
		size_t i = key.starts_with('-') ? 1 : 0;
		bool digits = false;
		bool dot = false;
		for (; i < key.size(); i++) {
			if (key[i] >= '0' && key[i] <= '9') digits = true;
			else if (key[i] == '.' && !dot) dot = true;
			else return false;
		}
		return digits && !key.ends_with('.');
	}

	// GetVar of a name with no var of its own but name.<sub> vars (a table SetVar flattened): a new table of them, one
	// level deep; number-like sub-keys become number keys. nil when there are none.
	void PushFlattenedTable(lua_State* L, const LwoNameValue::ValueType& vars, const std::u16string& name) {
		const std::u16string prefix = name + u".";
		auto it = vars.lower_bound(prefix);
		if (it == vars.end() || !it->first.starts_with(prefix)) {
			lua_pushnil(L);
			return;
		}
		lua_newtable(L);
		const int32_t table = lua_gettop(L);
		for (; it != vars.end() && it->first.starts_with(prefix); ++it) {
			const auto key = GeneralUtils::UTF16ToWTF8(std::u16string_view(it->first).substr(prefix.size()));
			if (IsNumberKey(key)) lua_pushnumber(L, static_cast<lua_Number>(std::strtod(key.c_str(), nullptr)));
			else lua_pushlstring(L, key.data(), key.size());
			Lua::Object::PushVarIn(L, vars, it->first);
			lua_settable(L, table);
		}
	}

	template<typename Sink>
	void StoreNumber(lua_State* L, Sink& sink, const std::u16string& name, int32_t index) {
		// The value as text decides the type: a fraction is a double, a whole number an int64, and a positive whole
		// number too big for 32 bits is kept as text
		const std::string text = lua_tostring(L, index);
		if (text.find_first_of(".,") != std::string::npos) {
			std::string dotted = text;
			for (auto& c : dotted) if (c == ',') c = '.';
			sink.template Set<double>(name, std::strtod(dotted.c_str(), nullptr));
			return;
		}
		const bool digits = !text.empty() && text.find_first_not_of("0123456789", text[0] == '-' ? 1 : 0) == std::string::npos && text != "-";
		const int64_t value = std::strtoll(text.c_str(), nullptr, 10);
		if (digits && text[0] != '-' && (text.size() > 10 || value > UINT32_MAX)) {
			sink.template Set<std::string>(name, text);
			return;
		}
		sink.template Set<uint64_t>(name, static_cast<uint64_t>(value));
	}

	template<typename Sink>
	void StoreValue(lua_State* L, Sink& sink, const std::u16string& name, int32_t index) {
		switch (lua_type(L, index)) {
		case LUA_TNIL:
		case LUA_TNONE:
			sink.Remove(name);
			return;
		case LUA_TBOOLEAN:
			sink.template Set<bool>(name, lua_toboolean(L, index) != 0);
			return;
		case LUA_TNUMBER:
			StoreNumber(L, sink, name, index);
			return;
		case LUA_TSTRING: {
			// a numeric string is stored as the number; a leading "|" forces text and is dropped
			if (lua_isnumber(L, index)) {
				StoreNumber(L, sink, name, index);
				return;
			}
			std::string_view text(lua_tostring(L, index), lua_objlen(L, index));
			if (text.starts_with('|')) text.remove_prefix(1);
			sink.template Set<std::u16string>(name, GeneralUtils::UTF8ToUTF16(text));
			return;
		}
		case LUA_TTABLE: {
			// flattened into dotted keys: name.1, name.2 ... or name.key; a table inside it is an error
			const int32_t table = index > 0 ? index : lua_gettop(L) + index + 1;
			lua_pushnil(L);
			while (lua_next(L, table) != 0) {
				if (lua_type(L, -1) == LUA_TTABLE) luaL_error(L, "storing nested tables is not supported");
				lua_pushvalue(L, -2);
				const char* key = lua_tostring(L, -1);
				const std::u16string fullName = name + u"." + GeneralUtils::UTF8ToUTF16(key ? key : "");
				lua_pop(L, 1);
				StoreValue(L, sink, fullName, lua_gettop(L));
				lua_pop(L, 1);
			}
			return;
		}
		case LUA_TUSERDATA:
			if (const auto* const proxy = TestProxy(L, index)) sink.template Set<LWOOBJID>(name, proxy->id);
			return;
		default:
			// functions and other values are ignored
			return;
		}
	}

	// SetVar: the object's own vars
	struct LocalVars {
		Entity& entity;
		template<typename T> void Set(const std::u16string& name, const T& value) { entity.SetVar<T>(name, value); }
		void Remove(const std::u16string& name) { entity.RemoveVar(name); }
	};

	// SetNetworkVar: the object's network vars; what is set is collected for one ScriptNetworkVarUpdate
	struct NetworkVars {
		Entity& entity;
		std::string updates;
		template<typename T> void Set(const std::u16string& name, const T& value) {
			const auto it = entity.InsertNetworkVar<T>(name, value);
			if (!updates.empty()) updates += "\n";
			updates += it->second->GetString();
		}
		void Remove(const std::u16string& name) { entity.RemoveNetworkVar(name); }
	};
}

void Lua::Object::Register(lua_State* L, const luaL_Reg* extra) {
	luaL_newmetatable(L, PROXY_TYPE);

	lua_newtable(L);
	const luaL_Reg methods[] = {
		{ "GetID", &MethodGetID },
		{ "Exists", &MethodExists },
		{ "GetVar", &MethodGetVar },
		{ "SetVar", &MethodSetVar },
		{ "DeleteVar", &MethodDeleteVar },
		{ "SetNetworkVar", &MethodSetNetworkVar },
		{ "GetNetworkVar", &MethodGetNetworkVar },
		{ "GetLOT", &MethodGetLOT },
		{ "GetRotation", &MethodGetRotation },
		{ "DropLoot", &MethodDropLoot },
		{ "DropItems", &MethodDropItems },
		{ "GetStoredConfigData", &MethodGetStoredConfigData },
		{ "UnEquipItem", &MethodUnEquipItem },
		{ "VehicleGetCurrentLap", &MethodVehicleGetCurrentLap },
		{ "UIMessageServerToSingleClient", &MethodUIMessageServerToSingleClient },
		{ "SetPhysicsVolumeEffect", &MethodSetPhysicsVolumeEffect },
		{ "RemoveFromAllThreatLists", &MethodRemoveFromAllThreatLists },
		{ "SetPhysicsVolumeEffectStatus", &MethodSetPhysicsVolumeEffectStatus },
		{ "GetHolidayEvent", &MethodGetHolidayEvent },
		{ "ConfigureRacingControl", &MethodConfigureRacingControl },
		{ "RotateObject", &MethodRotateObject },
		{ "SetParentObj", &MethodSetParentObj },
		{ "RollCurrency", &MethodRollCurrency },
		{ "DropCurrency", &MethodDropCurrency },
		{ "GetLocationsVisited", &MethodGetLocationsVisited },
		{ "ModifyImagination", &MethodModifyImagination },
		{ "GetParallelPosition", &MethodGetParallelPosition },
		{ "ChatMessageForZone", &MethodChatMessageForZone },
		{ "IsObjectSmashable", &MethodIsObjectSmashable },
		{ "ClearInventory", &MethodClearInventory },
		{ "GetPossessedObject", &MethodGetPossessedObject },
		{ "PossessObject", &MethodPossessObject },
		{ "RebuildReset", &MethodRebuildReset },
		{ "PropertyGetState", &MethodPropertyGetState },
		{ "CompleteActivity", &MethodCompleteActivity },
		{ "CompleteMission", &MethodCompleteMission },
		{ nullptr, nullptr },
	};
	for (const auto* m = methods; m->name; ++m) {
		lua_pushcfunction(L, m->func);
		lua_setfield(L, -2, m->name);
	}
	for (const auto* m = extra; m && m->name; ++m) {
		lua_pushcfunction(L, m->func);
		lua_setfield(L, -2, m->name);
	}
	// game messages sent as methods (generated glue)
	for (const auto& method : Lua::Messages::GetMethods()) {
		lua_pushcfunction(L, method.send);
		lua_setfield(L, -2, method.name);
	}
	lua_pushcclosure(L, &Index, 1);
	lua_setfield(L, -2, "__index");

	lua_pushcfunction(L, &Equal);
	lua_setfield(L, -2, "__eq");
	lua_pushcfunction(L, &ToString);
	lua_setfield(L, -2, "__tostring");
	lua_pushliteral(L, "object");
	lua_setfield(L, -2, "__metatable");
	lua_pop(L, 1);
}

void Lua::Object::Push(lua_State* L, LWOOBJID id) {
	auto* const proxy = static_cast<Proxy*>(lua_newuserdata(L, sizeof(Proxy)));
	proxy->id = id;
	luaL_getmetatable(L, PROXY_TYPE);
	lua_setmetatable(L, -2);
}

void Lua::Object::Push(lua_State* L, const Entity* entity) {
	if (!entity) lua_pushnil(L);
	else Push(L, entity->GetObjectID());
}

std::optional<LWOOBJID> Lua::Object::ToID(lua_State* L, int32_t index) {
	if (const auto* const proxy = TestProxy(L, index)) return proxy->id;
	if (lua_type(L, index) == LUA_TSTRING) return GeneralUtils::TryParse<LWOOBJID>(lua_tostring(L, index));
	return std::nullopt;
}

Entity* Lua::Object::ToEntity(lua_State* L, int32_t index) {
	const auto id = ToID(L, index);
	if (!id || !Game::entityManager) return nullptr;
	return Game::entityManager->GetEntity(*id);
}

void Lua::Object::PushVar(lua_State* L, const Entity& entity, const std::u16string& name) {
	PushVarIn(L, entity.GetSettings().values, name);
}

void Lua::Object::PushNetworkVar(lua_State* L, const Entity& entity, const std::u16string& name) {
	PushVarIn(L, entity.GetNetworkSettings().values, name);
}

void Lua::Object::PushVarIn(lua_State* L, const LwoNameValue::ValueType& vars, const std::u16string& name) {
	const auto it = vars.find(name);
	if (it == vars.end() || !it->second) {
		PushFlattenedTable(L, vars, name);
		return;
	}
	const auto* const data = it->second.get();
	switch (data->GetValueType()) {
	case LDF_TYPE_UTF_16: {
		const auto text = GeneralUtils::UTF16ToWTF8(static_cast<const LDFData<std::u16string>*>(data)->GetValue());
		lua_pushlstring(L, text.data(), text.size());
		break;
	}
	case LDF_TYPE_UTF_8: {
		const auto& text = static_cast<const LDFData<std::string>*>(data)->GetValue();
		lua_pushlstring(L, text.data(), text.size());
		break;
	}
	case LDF_TYPE_S32:
		lua_pushnumber(L, static_cast<lua_Number>(static_cast<const LDFData<int32_t>*>(data)->GetValue()));
		break;
	case LDF_TYPE_U32:
		lua_pushnumber(L, static_cast<lua_Number>(static_cast<const LDFData<uint32_t>*>(data)->GetValue()));
		break;
	case LDF_TYPE_FLOAT:
		lua_pushnumber(L, static_cast<lua_Number>(static_cast<const LDFData<float>*>(data)->GetValue()));
		break;
	case LDF_TYPE_DOUBLE:
		lua_pushnumber(L, static_cast<lua_Number>(static_cast<const LDFData<double>*>(data)->GetValue()));
		break;
	case LDF_TYPE_U64: {
		// an int64 too big for 32 bits comes back as its text, as SetVar stores one
		const auto value = static_cast<int64_t>(static_cast<const LDFData<uint64_t>*>(data)->GetValue());
		if (value > static_cast<int64_t>(UINT32_MAX)) {
			const auto text = std::to_string(value);
			lua_pushlstring(L, text.data(), text.size());
		} else {
			lua_pushnumber(L, static_cast<lua_Number>(value));
		}
		break;
	}
	case LDF_TYPE_BOOLEAN:
		lua_pushboolean(L, static_cast<const LDFData<bool>*>(data)->GetValue());
		break;
	case LDF_TYPE_OBJID:
		Push(L, static_cast<const LDFData<LWOOBJID>*>(data)->GetValue());
		break;
	default:
		lua_pushnil(L);
		break;
	}
}

namespace {
	struct ConfigData {
		LwoNameValue& config;
		template<typename T> void Set(const std::u16string& name, const T& value) { config.Insert(name, value); }
		void Remove(const std::u16string& name) { config.Erase(name); }
	};
}

void Lua::Object::StoreConfig(lua_State* L, LwoNameValue& config, const std::u16string& name, int32_t index) {
	ConfigData data{ config };
	StoreValue(L, data, name, index);
}

void Lua::Object::SetVar(lua_State* L, Entity& entity, const std::u16string& name, int32_t index) {
	LocalVars vars{ entity };
	StoreValue(L, vars, name, index);
}

void Lua::Object::SetNetworkVar(lua_State* L, Entity& entity, const std::u16string& name, int32_t index) {
	NetworkVars vars{ entity };
	StoreValue(L, vars, name, index);
	// clients merge an update into what they have and never delete, so a removal sends nothing
	if (!vars.updates.empty()) entity.SendNetworkVar(vars.updates, UNASSIGNED_SYSTEM_ADDRESS);
}

#pragma once

#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

#include "MessageType/Game.h"

class User;
class Entity;
class NiPoint3;
enum class eMissionState : int32_t;
enum class ePetTamingNotifyType : uint32_t;
enum class eQuickBuildState : uint32_t;

namespace GameMessages {
	struct GameMsg;
	struct ShootingGalleryFire;
};

namespace CppScripts {
	class Script;

	/**
	 * What a script declares at its object's script component Startup: the game messages it handles, each bound to one
	 * of its methods (the client's script component registers every message its script has a handler for). One handler
	 * per message per script: registering a message again replaces the earlier handler, so a derived script registers
	 * after its parent's RegisterMessages and wins.
	 *
	 * A handler is a method of the script taking (Entity* self, Msg& msg), Msg being the message's struct (the same
	 * struct the components use), returning void or bool (true: handled). Register<&MyScript::OnTimerDone>().
	 */
	class ScriptRegistrar {
	public:
		using Thunk = bool (*)(Script& script, Entity& self, GameMessages::GameMsg& msg);
		struct Entry {
			MessageType::Game msgId;
			Thunk thunk;
		};

		template<auto Handler>
		void Register() {
			using Traits = HandlerTraits<decltype(Handler)>;
			using Msg = typename Traits::Msg;
			static_assert(std::is_base_of_v<Script, typename Traits::Class>, "A script handler is a method of a script");
			Add(Msg{}.msgId, &Call<Handler>);
		}

		const std::vector<Entry>& GetEntries() const { return m_Entries; }

		// A handler bound at run time (a Lua script's messages: one thunk for all of them, which reads msg.msgId)
		void AddThunk(const MessageType::Game msgId, const Thunk thunk) { Add(msgId, thunk); }

	private:
		template<typename>
		struct HandlerTraits;
		template<typename Ret, typename C, typename S, typename M>
		struct HandlerTraits<Ret(C::*)(S, M&)> {
			using Class = C;
			using Self = S;
			using Msg = M;
		};

		template<auto Handler>
		static bool Call(Script& script, Entity& self, GameMessages::GameMsg& msg) {
			using Traits = HandlerTraits<decltype(Handler)>;
			auto& typedScript = Downcast<typename Traits::Class>(script);
			auto& typedMsg = static_cast<typename Traits::Msg&>(msg);
			// self as Entity* (as the virtual hooks) or Entity&
			auto&& selfArg = [&self]() -> decltype(auto) {
				if constexpr (std::is_pointer_v<typename Traits::Self>) return &self;
				else return (self);
			}();
			using Result = decltype((typedScript.*Handler)(selfArg, typedMsg));
			if constexpr (std::is_same_v<Result, bool>) {
				return (typedScript.*Handler)(selfArg, typedMsg);
			} else {
				(typedScript.*Handler)(selfArg, typedMsg);
				return true;
			}
		}

		// A script class that inherits CppScripts::Script virtually (the mixins) needs dynamic_cast
		template<typename C>
		static C& Downcast(Script& script) {
			if constexpr (requires { static_cast<C&>(script); }) return static_cast<C&>(script);
			else return dynamic_cast<C&>(script);
		}

		void Add(const MessageType::Game msgId, const Thunk thunk) {
			for (auto& entry : m_Entries) {
				if (entry.msgId != msgId) continue;
				entry.thunk = thunk;
				return;
			}
			m_Entries.push_back({ msgId, thunk });
		}

		std::vector<Entry> m_Entries;
	};

	/**
	 * Base class for all scripts. Includes virtual methods to be overridden to handle LUA equivelent events.
	 *
	 * All methods pass 'self' as the first parameter, this is the associated parent entity for the event.
	 * There will only ever be one instance of each script.
	 *
	 * Do not use class members as entity specific variables unless you're sure there will only event be one instance of this script.
	 * Do use class members as script wide variables, variables all entities which this script will access.
	 *
	 * Use self->GetVar<type_t>(u"variable_name") and self->SetVar<type_t>(u"variable_name", value) to manage variables.
	 *
	 * Designed to yield as close to a 1:1 mapping as possible with LUA.
	 * There will be events which are not implemented or inheritetly LUA features not easily translated to C++.
	 * Most of the time these can be worked around or ignored.
	 */
	class Script {
	public:
		virtual ~Script() = default;

		/**
		 * Declares the messages this script handles (see ScriptRegistrar), called by the script component at its Startup.
		 * A script that overrides it calls its parent script's RegisterMessages first, unless the parent is
		 * CppScripts::Script itself.
		 * A script that handles no message needs no override.
		 */
		virtual void RegisterMessages(ScriptRegistrar& registrar) {}

		// The script state machine's messages by name ("TimerDone"), as AddMessage lists them: a script that can
		// hear them registers its handler for each it knows, and logs the rest
		virtual void RegisterNamedMessages(const std::vector<std::string>& names, ScriptRegistrar& registrar) {}

		// A state's onEnter / onExit: function of the script's global table named table, called with (self)
		virtual void OnStateFunction(Entity& self, const std::string& table, const char* function) {}

		/**
		 * Invoked one frame after the script is loaded.
		 *
		 * Equivalent to 'function onStartup(self)'
		 */
		virtual void OnStartup(Entity* self) {};

		/**
		 * Invoked upon a player exiting the modular build minigame.
		 *
		 * Equivalent to 'function onModularBuildExit(self, msg)'
		 */
		virtual void OnModularBuildExit(Entity* self, Entity* player, bool bCompleted, std::vector<LOT> modules) {};

		/**
		 * Invoked when a player has resurrected.
		 *
		 * Equivalent to 'function onPlayerResurrected(self, msg)'
		 */
		virtual void OnPlayerResurrected(Entity* self, Entity* player) {};

		/**
		 * Invoked when this quickbuild has been completed.
		 *
		 * Equivalent to 'function OnQuickBuildComplete(self, msg)'
		 */
		virtual void OnQuickBuildComplete(Entity* self, Entity* target) {};

		/**
		 * Invoked when self has received either a hit or heal.  Only used for scripts subscribed to an entity.
		 *
		 * Equivalent to 'function notifyHitOrHealResult(self, msg)'
		 */
		virtual void NotifyHitOrHealResult(Entity* self, Entity* attacker, int32_t damage) {};

		virtual void NotifyPlayerResurrectionFinished(Entity& self, GameMessages::PlayerResurrectionFinished& msg) {};

		/**
		 * Invoked when an object self subscribed to ("FireEvent") was sent a FireEvent.
		 *
		 * Equivalent to 'function notifyFireEvent(self, other, msg)'
		 */
		virtual void NotifyFireEvent(Entity* self, Entity* other, const std::string& args) {};

		/**
		 * Invoked when a player self subscribed to ("CelebrationCompleted") has finished a celebration. The client's
		 * message carries nothing, so a script that needs to know which one remembers what it started.
		 *
		 * Equivalent to 'function notifyCelebrationCompleted(self, player, msg)'
		 */
		virtual void NotifyCelebrationCompleted(Entity* self, Entity* player) {};

		/**
		 * Invoked when a rider of a rail activator self subscribed to ("PlayerRailArrivedNotification") reaches a
		 * waypoint of its rail path.
		 *
		 * Equivalent to 'function notifyPlayerRailArrivedNotification(self, activator, msg)'
		 */
		virtual void NotifyPlayerRailArrived(Entity* self, Entity* activator, const std::u16string& pathName, int32_t waypointNumber) {};

		/**
		 * Invoked once per frame.
		 *
		 * No LUA eqivalent.
		 */
		virtual void OnUpdate(Entity* self) {};

		/**
		 * Invoked when this property has been rented.
		 *
		 * Equivalent to 'function onZonePropertyRented(self, msg)'
		 */
		virtual void OnZonePropertyRented(Entity* self, Entity* renter) {};

		/**
		 * Invoked when the object's switch is turned on (by activator) or off (by deactivator).
		 *
		 * Equivalent to 'function onObjectActivated(self, msg)' and 'function onObjectDeactivated(self, msg)'
		 */
		virtual void OnObjectActivated(Entity* self, Entity* activator, int32_t componentID) {};
		virtual void OnObjectDeactivated(Entity* self, Entity* deactivator) {};

		/**
		 * Invoked when a player has begun to edit this property.
		 *
		 * Equivalent to 'function onZonePropertyEditBegin(self, msg)'
		 */
		virtual void OnZonePropertyEditBegin(Entity* self) {};

		/**
		 * Invoked when a player has concluded editing this property.
		 *
		 * Equivalent to 'function onZonePropertyEditEnd(self, msg)'
		 */
		virtual void OnZonePropertyEditEnd(Entity* self) {};

		/**
		 * Invoked when self arrived at a moving platform waypoint.
		 *
		 * Equivalent to 'function onWaypointReached(self, msg)'
		 */
		virtual void OnWaypointReached(Entity* self, uint32_t waypointIndex) {};

		/**
		 * Used by items to tell their owner that they were equipped.
		 *
		 * @param itemOwner The owner of the item
		 * @param itemObjId The items Object ID
		 */
		virtual void OnFactionTriggerItemEquipped(Entity* itemOwner, LWOOBJID itemObjId) {};

		/**
		 * Used by items to tell their owner that they were unequipped.
		 *
		 * @param itemOwner The owner of the item
		 * @param itemObjId The items Object ID
		 */
		virtual void OnFactionTriggerItemUnequipped(Entity* itemOwner, LWOOBJID itemObjId) {};

		/**
		 * Invoked when target, which self asked for notifications of a message (Entity::AddNotificationRequest), handled
		 * that message.
		 *
		 * Equivalent to 'function notify<Message>(self, target, msg)'
		 */
		virtual void OnNotification(Entity& self, Entity& target, GameMessages::GameMsg& msg) {};

	};

	Script* const GetScript(Entity* parent, const std::string& scriptName);

	// The C++ port of a script path, or nullptr when there is none (the Lua engine falls back to it)
	Script* GetCppScript(const std::string& scriptName);

	// The server part of a client-only script (its ScriptComponent row has no server script) whose use the server still
	// answers: the prototype's play buttons let the player start the speed their client script casts, and its play and stop
	// buttons end the use. nullptr for any other.
	Script* GetClientScriptServerPart(const std::string& clientScriptName);

	// Get the invalid script.  Would be a static variable of the namespace, but that would be
	// more cluttery to use.  Also this allows us to control where this invalid script is defined and initialized
	// since we dont want anyone externally modifying it.
	Script* const GetInvalidScript();

	// Whether a script name has a C++ port, or is one left out on purpose (the empty script and the like)
	bool IsPorted(const std::string& scriptName);

	// The names of every script with a C++ port (the script map), for tests and reports
	std::vector<std::string> GetPortedScriptNames();
};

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

		// Transitional (removed once every script registers its messages): the script has not been converted and
		// still hears of every message through its virtual hooks
		void UseLegacyHooks() { m_LegacyHooks = true; }

		const std::vector<Entry>& GetEntries() const { return m_Entries; }
		bool UsesLegacyHooks() const { return m_LegacyHooks; }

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
		bool m_LegacyHooks = false;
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
		 *
		 * Transitional: the default keeps an unconverted script on its virtual hooks below.
		 */
		virtual void RegisterMessages(ScriptRegistrar& registrar) { registrar.UseLegacyHooks(); }

		/**
		 * Invoked one frame after the script is loaded.
		 *
		 * Equivalent to 'function onStartup(self)'
		 */
		virtual void OnStartup(Entity* self) {};

		/**
		 * Invoked upon an entity entering the phantom collider on self.
		 *
		 * Equivalent to 'function onCollisionPhantom(self, msg)'
		 */
		virtual void OnCollisionPhantom(Entity* self, Entity* target) {};

		/**
		 * Invoked upon an entity leaving the phantom collider on self.
		 *
		 * Equivalent to 'function onOffCollisionPhantom(self, msg)'
		 */
		virtual void OnOffCollisionPhantom(Entity* self, Entity* target) {};

		/**
		 * Invoked when a player accepted a mission.
		 *
		 * Equivalent to 'function onMissionDialogueOK(self, msg)'
		 */
		virtual void OnMissionDialogueOK(Entity* self, Entity* target, int missionID, eMissionState missionState) {};

		/**
		 * Invoked when the client or the server invoked an event server-side.
		 *
		 * Equivalent to 'function onFireEventServerSide(self, msg)'
		 */
		virtual void OnFireEventServerSide(Entity* self, Entity* sender, std::string args, int32_t param1, int32_t param2, int32_t param3) {};

		/**
		 * Invoked upon sending a object notification.
		 *
		 * Equivalent to 'function onNotifyObject(self, msg)'
		 */
		virtual void OnNotifyObject(Entity* self, Entity* sender, const std::string& name, int32_t param1 = 0, int32_t param2 = 0) {};

		/**
		 * Invoked upon a player exiting the modular build minigame.
		 *
		 * Equivalent to 'function onModularBuildExit(self, msg)'
		 */
		virtual void OnModularBuildExit(Entity* self, Entity* player, bool bCompleted, std::vector<LOT> modules) {};

		/**
		 * Invoked when a player has loaded into the zone.
		 *
		 * Equivalent to 'function onPlayerLoaded(self, msg)'
		 */
		virtual void OnPlayerLoaded(Entity* self, Entity* player) {};

		/**
		 * Invoked when a player has died.
		 *
		 * Equivalent to 'function onPlayerDied(self, msg)'
		 */
		virtual void OnPlayerDied(Entity* self, Entity* player) {};

		/**
		 * Invoked when a player has resurrected.
		 *
		 * Equivalent to 'function onPlayerResurrected(self, msg)'
		 */
		virtual void OnPlayerResurrected(Entity* self, Entity* player) {};

		/**
		 * Invoked when a player has left the zone.
		 *
		 * Equivalent to 'function onPlayerExit(self, msg)'
		 */
		virtual void OnPlayerExit(Entity* self, Entity* player) {};

		/**
		 * Invoked when a player has interacted with the proximity collider on self.
		 *
		 * Equivalent to 'function onProximityUpdate(self, msg)'
		 *
		 * @param name  The name of the proximity collider recviving an interaction.
		 * @param status "ENTER" if a player has entered the proximity collider; "LEAVE" if a player has left the proximity collider
		 */
		virtual void OnProximityUpdate(Entity* self, Entity* entering, std::string name, std::string status) {};

		/**
		 * Invoked when a timer on self has expired.
		 *
		 * Equivalent to 'function onTimerDone(self, msg)'
		 */
		virtual void OnTimerDone(Entity* self, std::string timerName) {};

		/**
		 * Invoked when a player interactions with self.
		 *
		 * Equivalent to 'function onUse(self, msg)'
		 */
		virtual void OnUse(Entity* self, Entity* user) {};

		/**
		 * Invoked when self has died.
		 *
		 * Equivalent to 'function onDie(self, msg)'
		 */
		virtual void OnDie(Entity* self, Entity* killer) {};

		/**
		 * Invoked when self has received a hit.
		 *
		 * Equivalent to 'function onHit(self, msg)'
		 */
		virtual void OnHit(Entity* self, Entity* attacker) {};

		/**
		 * Invoked when self has received an emote from a player.
		 *
		 * Equivalent to 'function onEmoteReceived(self, msg)'
		 */
		virtual void OnEmoteReceived(Entity* self, int32_t emote, Entity* target) {};

		/**
		 * Invoked when a player has started building this quickbuild.
		 *
		 * Equivalent to 'function onQuickBuildStart(self, msg)'
		 */
		virtual void OnQuickBuildStart(Entity* self, Entity* target) {};

		/**
		 * Invoked when this quickbuild has changed state.
		 *
		 * Equivalent to 'function onQuickBuildNotifyState(self, msg)'
		 */
		virtual void OnQuickBuildNotifyState(Entity* self, eQuickBuildState state) {};

		/**
		 * Invoked when this quickbuild has been completed.
		 *
		 * Equivalent to 'function OnQuickBuildComplete(self, msg)'
		 */
		virtual void OnQuickBuildComplete(Entity* self, Entity* target) {};

		/**
		 * Invoked when self has received either a hit or heal.
		 *
		 * Equivalent to 'function onHitOrHealResult(self, msg)'
		 */
		virtual void OnHitOrHealResult(Entity* self, Entity* attacker, int32_t damage) {};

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
		 * Invoked when a player has responsed to a mission.
		 *
		 * Equivalent to 'function onRespondToMission(self, msg)'
		 */
		virtual void OnRespondToMission(Entity* self, int missionID, Entity* player, int reward) {};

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
		 * Invoked when a player has equipped a model while editing this property.
		 *
		 * Equivalent to 'function onZonePropertyModelEquipped(self, msg)'
		 */
		virtual void OnZonePropertyModelEquipped(Entity* self) {};

		/**
		 * Invoked when a player has placed a model while editing this property.
		 *
		 * Equivalent to 'function onZonePropertyModelPlaced(self, msg)'
		 */
		virtual void OnZonePropertyModelPlaced(Entity* self, Entity* player) {};

		/**
		 * Invoked when a player has picked up a model while editing this property.
		 *
		 * Equivalent to 'function onZonePropertyModelPickedUp(self, msg)'
		 */
		virtual void OnZonePropertyModelPickedUp(Entity* self, Entity* player) {};

		/**
		 * Invoked when a player removed a model while editing this property.
		 *
		 * Equivalent to 'function onZonePropertyModelRemoved(self, msg)'
		 */
		virtual void OnZonePropertyModelRemoved(Entity* self, Entity* player) {};

		/**
		 * Invoked when a player removed a model while holding it when editing this property.
		 *
		 * Equivalent to 'function onZonePropertyModelRemoved(self, msg)'
		 */
		virtual void OnZonePropertyModelRemovedWhileEquipped(Entity* self, Entity* player) {};

		/**
		 * Invoked when a player rotated a model while editing this property.
		 *
		 * Equivalent to 'function onZonePropertyModelRotated(self, msg)'
		 */
		virtual void OnZonePropertyModelRotated(Entity* self, Entity* player) {};

		/**
		 * Invoked when the pet taming minigame encounted an event.
		 *
		 * Equivalent to 'function onNotifyPetTamingMinigame(self, msg)'
		 */
		virtual void OnNotifyPetTamingMinigame(Entity* self, Entity* tamer, ePetTamingNotifyType type) {};

		/**
		 * Invoked when a player responded to a message box.
		 *
		 * Equivalent to 'function onMessageBoxResponse(self, msg)'
		 */
		virtual void OnMessageBoxResponse(Entity* self, Entity* sender, int32_t button, const std::u16string& identifier, const std::u16string& userData) {};

		/**
		 * Invoked when a player responded to a choice box.
		 *
		 * Equivalent to 'function onChoiceBoxResponse(self, msg)'
		 */
		virtual void OnChoiceBoxResponse(Entity* self, Entity* sender, int32_t button, const std::u16string& buttonIdentifier, const std::u16string& identifier) {};

		/**
		 * Invoked when self arrived at a moving platform waypoint.
		 *
		 * Equivalent to 'function onWaypointReached(self, msg)'
		 */
		virtual void OnWaypointReached(Entity* self, uint32_t waypointIndex) {};

		/**
		 * Invoked when a moving platform stops at the waypoint it was sent to (the client's ArrivedAtDesiredWaypoint).
		 */
		virtual void OnArrivedAtDesiredWaypoint(Entity* self, uint32_t waypointIndex) {};

		/**
		 * Invoked when a moving platform reaches the first or last waypoint of its path (PlatformAtLastWaypoint).
		 */
		virtual void OnPlatformAtLastWaypoint(Entity* self) {};

		/**
		 * Invoked when a moving platform leaves a waypoint after waiting there (the Departed message, path type
		 * "movingPlatform"), with the waypoint it leaves.
		 *
		 * Equivalent to 'function onDeparted(self, msg)'
		 */
		virtual void OnDeparted(Entity* self, uint32_t waypointIndex) {};

		/**
		 * Invoked when a player fired a skill event on self.
		 *
		 * Equivalent to 'function onSkillEventFired(self, msg)'
		 */
		virtual void OnSkillEventFired(Entity* self, Entity* caster, const std::string& message) {};

		/**
		 * Invoked when self casted a skill.
		 *
		 * Equivalent to 'function onSkillCast(self, msg)'
		 */
		virtual void OnSkillCast(Entity* self, uint32_t skillID) {};

		/**
		 * Invoked when a player on a rail reaches a waypoint
		 * Equivalent to: 'onPlayerRailArrivedNotification(self, msg)'
		 * @param self the parent of the script
		 * @param sender the entity that sent the event
		 * @param pathName the name of the path the entity was on
		 * @param waypoint the waypoint number of the path the entity was on
		 */
		virtual void OnPlayerRailArrived(Entity* self, Entity* sender, const std::u16string& pathName, int32_t waypoint) {};

		/**
		 * Used by legacy minigames to indicate something has changed about the activity
		 * @param self the entity the script belongs to
		 * @param senderID the sender of the message
		 * @param value1 some value to represent the change
		 * @param value2 some other value to represent the change
		 * @param stringValue some string value to represent the change
		 */
		virtual void OnActivityStateChangeRequest(Entity* self, const LWOOBJID senderID, const int32_t value1,
			const int32_t value2, const std::u16string& stringValue) {
		};

		virtual void OnCinematicUpdate(Entity* self, Entity* sender, eCinematicEvent event, const std::u16string& pathName,
			float_t pathTime, float_t totalTime, int32_t waypoint) {
		};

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
		 * Handles exiting a scripted activity
		 *
		 * @param sender
		 * @param player the player to remove
		 * @param canceled if it was done via the cancel button
		 */
		virtual void OnRequestActivityExit(Entity* sender, LWOOBJID player, bool canceled) {};

		virtual void OnZoneLoadedInfo(Entity* self, const GameMessages::ZoneLoadedInfo& info) {};

		/**
		 * @brief Handles notifying when activity data is done
		 * 
		 * @param self 
		 * @param notify The parameters of the notification
		 */
		virtual void OnActivityNotify(Entity* self, GameMessages::ActivityNotify& notify) {};

		/**
		 * @brief handles shooting gallery fire
		 * 
		 * @param self 
		 * @param fire The firing data
		 */
		virtual void OnShootingGalleryFire(Entity& self, GameMessages::ShootingGalleryFire& fire) {};

		/**
		 * @brief Handles when a child is loaded
		 * 
		 * @param self 
		 * @param fire The child info
		 */
		virtual void OnChildLoaded(Entity& self, GameMessages::ChildLoaded& childLoaded) {};

		virtual void OnChildRemoved(Entity& self, GameMessages::ChildRemoved& childRemoved) {};
	};

	Script* const GetScript(Entity* parent, const std::string& scriptName);

	// Get the invalid script.  Would be a static variable of the namespace, but that would be
	// more cluttery to use.  Also this allows us to control where this invalid script is defined and initialized
	// since we dont want anyone externally modifying it.
	Script* const GetInvalidScript();

	// Whether a script name has a C++ port, or is one left out on purpose (the empty script and the like)
	bool IsPorted(const std::string& scriptName);
};

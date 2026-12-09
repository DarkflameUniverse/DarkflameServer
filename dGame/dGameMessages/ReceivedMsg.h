#ifndef RECEIVEDMSG_H
#define RECEIVEDMSG_H

#include "GameMessages.h"
#include "Entity.h"
#include "Logger.h"
#include "PlayerManager.h"
#include "StringifiedEnum.h"

namespace GameMessages {
	// A message a client sends that the target object's components handle, as the client's objects do: the
	// dispatcher deserializes it and hands it to every handler the target registered for it (RegisterMsg), in
	// registration order, as an Event carrying the sender. The message itself declares no Handle.
	// Event is the local event the handlers take: NetGameMsgEvent<Msg>, or a type derived from it.
	template<typename Msg, typename Event = NetGameMsgEvent<Msg>>
	struct Received final : public Msg {
		static_assert(std::is_base_of_v<NetGameMsg, Msg>, "Received carries a NetGameMsg");
		static_assert(std::is_base_of_v<NetGameMsgEvent<Msg>, Event>, "Event is the message's local event");

		void Handle(Entity& entity, const SystemAddress& sysAddr) {
			// A message that names kMoveIntoEvent (a hot one with data to copy) hands its contents to the event: it is not
			// used again after Handle
			Event event = [this] {
				if constexpr (requires { Msg::kMoveIntoEvent; }) return Event(std::move(static_cast<Msg&>(*this)));
				else return Event(static_cast<const Msg&>(*this));
			}();
			event.sysAddr = sysAddr;
			event.sender = PlayerManager::GetPlayer(sysAddr);
			if (!entity.HandleMsg(event)) {
				LOG_DEBUG("No handler on %llu (LOT %i) took GM %i, %s", entity.GetObjectID(), entity.GetLOT(), this->msgId, StringifiedEnum::ToString(this->msgId).data());
			}
		}
	};

	// One entry of the dispatcher's whitelist: makes the empty message to read into, and hands the read message to the
	// target's handlers (nullptr: the message is read and dropped, nothing handles it).
	struct ReceivedEntry {
		std::unique_ptr<NetGameMsg> (*create)();
		void (*deliver)(NetGameMsg& msg, Entity& entity, const SystemAddress& sysAddr);
	};

	// A message that goes to the target's handlers (create makes a Received<Msg, Event>, so deliver may cast to it)
	template<typename Msg, typename Event = NetGameMsgEvent<Msg>>
	ReceivedEntry Receive() {
		return {
			[]() -> std::unique_ptr<NetGameMsg> { return std::make_unique<Received<Msg, Event>>(); },
			[](NetGameMsg& msg, Entity& entity, const SystemAddress& sysAddr) { static_cast<Received<Msg, Event>&>(msg).Handle(entity, sysAddr); },
		};
	}

	// A message the client sends that the server reads and does nothing with
	template<typename Msg>
	ReceivedEntry ReadAndDrop() {
		return { []() -> std::unique_ptr<NetGameMsg> { return std::make_unique<Msg>(); }, nullptr };
	}

	// The player that answered a box shown to target (a message box or a choice box): the player at the sender's
	// address, when the answer is addressed to that player or to an object. A box is never answered for another
	// player. nullptr when there is no one whose answer to act on (a server-internal send has no one answering).
	template<typename Msg>
	Entity* BoxAnswerer(const NetGameMsgEvent<Msg>& event, const Entity* const target) {
		if (!event.IsFromClient() || !event.sender) return nullptr;
		if (target != event.sender && target->IsPlayer()) return nullptr;
		return event.sender;
	}
}

#endif // RECEIVEDMSG_H

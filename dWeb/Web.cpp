#include "Web.h"
#include "Game.h"
#include "magic_enum.hpp"
#include "json.hpp"
#include "Logger.h"
#include "eHTTPMethod.h"
#include "GeneralUtils.h"
#include "JSONUtils.h"
#include "TokenBucket.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <ranges>

namespace Game {
	Web web;
}

namespace {
	const char* jsonContentType = "Content-Type: application/json\r\n";
	const std::string wsSubscribed = "{\"status\":\"subscribed\"}";
	const std::string wsUnsubscribed = "{\"status\":\"unsubscribed\"}";
	std::map<std::pair<eHTTPMethod, std::string>, HTTPRoute> g_HTTPRoutes;
	std::map<std::string, WSEvent> g_WSEvents;
	std::vector<std::pair<eHTTPMethod, HTTPPathHandler>> g_HTTPPathHandlers;
	std::vector<std::string> g_WSSubscriptions;
	WebConnectionLimits g_Limits{};
	// Set by Startup, see its pathHandlersOnly
	bool g_PathHandlersOnly{};

	// When each connection last sent or received anything, by its id. Not in its data, which holds its WebSocket subscriptions.
	std::map<decltype(mg_connection::id), uint64_t> g_LastActive;

	// The request limit of each address, by its bytes and whether it is IPv6
	using AddressKey = std::array<uint8_t, sizeof(mg_addr::ip) + 1>;
	std::map<AddressKey, TokenBucket> g_RequestLimits;
	// Addresses whose limits are kept at most. Past it the limits that have refilled are forgotten.
	constexpr size_t MAX_LIMITED_ADDRESSES = 4096;

	void MarkActive(const mg_connection* connection) {
		if (g_Limits.idleTimeoutMs != 0) g_LastActive[connection->id] = mg_millis();
	}

	bool IsIdle(const mg_connection* connection) {
		const auto lastActive = g_LastActive.find(connection->id);
		return lastActive != g_LastActive.end() && mg_millis() - lastActive->second > g_Limits.idleTimeoutMs;
	}

	bool IsSameAddress(const mg_addr& left, const mg_addr& right) {
		return left.is_ip6 == right.is_ip6 && memcmp(left.ip, right.ip, left.is_ip6 ? sizeof(left.ip) : 4) == 0;
	}

	AddressKey ToKey(const mg_addr& address) {
		AddressKey key{};
		memcpy(key.data(), address.ip, address.is_ip6 ? sizeof(address.ip) : 4);
		key.back() = address.is_ip6;
		return key;
	}

	// Takes one of the address's requests. Returns false when it made too many.
	bool TakeRequest(const mg_connection* connection) {
		if (g_Limits.requestBurstPerAddress == 0) return true;

		const auto now = TokenBucket::Clock::now();
		const auto key = ToKey(connection->rem);
		auto limit = g_RequestLimits.find(key);
		if (limit == g_RequestLimits.end()) {
			if (g_RequestLimits.size() >= MAX_LIMITED_ADDRESSES) {
				std::erase_if(g_RequestLimits, [now](const auto& entry) { return entry.second.IsFull(now); });
				// Every one is in use, so this address isn't limited until some refill
				if (g_RequestLimits.size() >= MAX_LIMITED_ADDRESSES) return true;
			}
			const TokenBucket bucket(static_cast<float>(g_Limits.requestBurstPerAddress), static_cast<float>(g_Limits.requestsPerSecondPerAddress), now);
			limit = g_RequestLimits.emplace(key, bucket).first;
		}

		return limit->second.TryTake(now);
	}
}

using json = nlohmann::json;

bool ValidateAuthentication(const mg_http_message* http_msg) {
	// TO DO: This is just a placeholder for now
	// use tokens or something at a later point if we want to implement authentication
	// bit using the listen bind address to limit external access is good enough to start with
	return true;
}

// Sends a reply that isn't JSON as it is
void SendRawReply(mg_connection* connection, const HTTPReply& reply) {
	// mongoose's printf has no %zu
	mg_printf(connection, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %llu\r\n\r\n",
		static_cast<int>(reply.status), reply.status == eHTTPStatusCode::OK ? "OK" : "Error", reply.contentType.c_str(), static_cast<uint64_t>(reply.message.size()));
	mg_send(connection, reply.message.data(), reply.message.size());
	// Mark the response done like mg_http_reply does, or mongoose never reads the next request on a kept-alive connection
	connection->is_resp = 0;
}

// A server of path handlers only answers what they answer, and anything else with an empty 404
void HandlePathHandlerMessage(mg_connection* connection, const mg_http_message& http_msg) {
	const std::string methodString(http_msg.method.buf, http_msg.method.len);
	const auto method = magic_enum::enum_cast<eHTTPMethod>(methodString).value_or(eHTTPMethod::INVALID);
	std::string uri(http_msg.uri.buf, http_msg.uri.len);
	std::ranges::transform(uri, uri.begin(), [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });

	const HTTPReply notFound{ .status = eHTTPStatusCode::NOT_FOUND, .message = "", .contentType = "text/plain" };
	HTTPReply reply = notFound;
	const auto handled = std::ranges::any_of(g_HTTPPathHandlers, [&](const auto& pathHandler) {
		return pathHandler.first == method && pathHandler.second(reply, uri);
	});
	// A handler that declined may have changed it
	if (!handled) reply = notFound;
	SendRawReply(connection, reply);
}

void HandleHTTPMessage(mg_connection* connection, const mg_http_message* http_msg) {
	if (g_PathHandlersOnly) {
		if (http_msg) HandlePathHandlerMessage(connection, *http_msg);
		return;
	}

	if (g_HTTPRoutes.empty() && g_HTTPPathHandlers.empty()) return;

	HTTPReply reply;
	
	if (!http_msg) {
		reply.status = eHTTPStatusCode::BAD_REQUEST;
		reply.message = "{\"error\":\"Invalid Request\"}";
	} else if (ValidateAuthentication(http_msg)) {
		
		// convert method from cstring to std string
		std::string method_string(http_msg->method.buf, http_msg->method.len);
		// get method from mg to enum
		const eHTTPMethod method = magic_enum::enum_cast<eHTTPMethod>(method_string).value_or(eHTTPMethod::INVALID);

		// convert uri from cstring to std string
		std::string uri(http_msg->uri.buf, http_msg->uri.len);
		std::transform(uri.begin(), uri.end(), uri.begin(), ::tolower);

		// convert body from cstring to std string
		std::string body(http_msg->body.buf, http_msg->body.len);

		// Special case for websocket
		if (uri == "/ws" && method == eHTTPMethod::GET) {
			mg_ws_upgrade(connection, const_cast<mg_http_message*>(http_msg), NULL);
			LOG_DEBUG("Upgraded connection to websocket: %d.%d.%d.%d:%i", MG_IPADDR_PARTS(&connection->rem.ip), connection->rem.port);
			// return cause they are now a websocket
			return;
		}

		// Handle HTTP request
		const auto routeItr = g_HTTPRoutes.find({method, uri});
		if (routeItr != g_HTTPRoutes.end()) {
			const auto& [_, route] = *routeItr;
			route.handle(reply, body);
		} else {
			const auto handled = std::ranges::any_of(g_HTTPPathHandlers, [&](const auto& pathHandler) {
				return pathHandler.first == method && pathHandler.second(reply, uri);
			});
			if (!handled) {
				reply.status = eHTTPStatusCode::NOT_FOUND;
				reply.message = "{\"error\":\"Not Found\"}";
			}
		}
	} else {
		reply.status = eHTTPStatusCode::UNAUTHORIZED;
		reply.message = "{\"error\":\"Unauthorized\"}";
	}
	if (reply.contentType != "application/json") {
		SendRawReply(connection, reply);
		return;
	}
	mg_http_reply(connection, static_cast<int>(reply.status), jsonContentType, reply.message.c_str());
}


void HandleWSMessage(mg_connection* connection, const mg_ws_message* ws_msg) {
	if (!ws_msg) {
		LOG_DEBUG("Received invalid websocket message");
		return;
	} else {
		LOG_DEBUG("Received websocket message: %.*s", static_cast<uint32_t>(ws_msg->data.len), ws_msg->data.buf);
		auto data = GeneralUtils::TryParse<json>(std::string(ws_msg->data.buf, ws_msg->data.len));
		if (data) {
			const auto& good_data = data.value();
			auto check = JSONUtils::CheckRequiredData(good_data, { "event" });
			if (!check.empty()) {
				LOG_DEBUG("Received invalid websocket message: %s", check.c_str());
			} else {
				const auto event = good_data["event"].get<std::string>();
				const auto eventItr = g_WSEvents.find(event);
				if (eventItr != g_WSEvents.end()) {
					const auto& [_, event] = *eventItr;
					event.handle(connection, good_data);
				} else {
					LOG_DEBUG("Received invalid websocket event: %s", event.c_str());
				}
			}
		} else {
			LOG_DEBUG("Received invalid websocket message: %.*s", static_cast<uint32_t>(ws_msg->data.len), ws_msg->data.buf);
		}
	}
}

// Handle websocket connection subscribing to an event
void HandleWSSubscribe(mg_connection* connection, json data) {
	auto check = JSONUtils::CheckRequiredData(data, { "subscription" });
	if (!check.empty()) {
		LOG_DEBUG("Received invalid websocket message: %s", check.c_str());
	} else {
		const auto subscription = data["subscription"].get<std::string>();
		// check subscription vector
		auto subItr = std::ranges::find(g_WSSubscriptions, subscription);
		if (subItr != g_WSSubscriptions.end()) {
			// get index of subscription
			auto index = std::distance(g_WSSubscriptions.begin(), subItr);
			connection->data[index] = SubscriptionStatus::SUBSCRIBED;
			// send subscribe message
			mg_ws_send(connection, wsSubscribed.c_str(), wsSubscribed.size(), WEBSOCKET_OP_TEXT);
			LOG_DEBUG("subscription %s subscribed", subscription.c_str());
		}
	}
}

// Handle websocket connection unsubscribing from an event
void HandleWSUnsubscribe(mg_connection* connection, json data) {
	auto check = JSONUtils::CheckRequiredData(data, { "subscription" });
	if (!check.empty()) {
		LOG_DEBUG("Received invalid websocket message: %s", check.c_str());
	} else {
		const auto subscription = data["subscription"].get<std::string>();
		// check subscription vector
		auto subItr = std::ranges::find(g_WSSubscriptions, subscription);
		if (subItr != g_WSSubscriptions.end()) {
			// get index of subscription
			auto index = std::distance(g_WSSubscriptions.begin(), subItr);
			connection->data[index] = SubscriptionStatus::UNSUBSCRIBED;
			// send unsubscribe message
			mg_ws_send(connection, wsUnsubscribed.c_str(), wsUnsubscribed.size(), WEBSOCKET_OP_TEXT);
			LOG_DEBUG("subscription %s unsubscribed", subscription.c_str());
		}
	}
}

void HandleWSGetSubscriptions(mg_connection* connection, json data) {
	// list subscribed and non subscribed subscriptions
	json response;
	// check subscription vector
	for (const auto& sub : g_WSSubscriptions) {
		auto subItr = std::ranges::find(g_WSSubscriptions, sub);
		if (subItr != g_WSSubscriptions.end()) {
			// get index of subscription
			auto index = std::distance(g_WSSubscriptions.begin(), subItr);
			if (connection->data[index] == SubscriptionStatus::SUBSCRIBED) {
				response["subscribed"].push_back(sub);
			} else {
				response["unsubscribed"].push_back(sub);
			}
		}
	}
	mg_ws_send(connection, response.dump().c_str(), response.dump().size(), WEBSOCKET_OP_TEXT);
}

void HandleMessages(mg_connection* connection, int message, void* message_data) {
	if (!Game::web.IsEnabled()) return;
	switch (message) {
		case MG_EV_ACCEPT: {
			MarkActive(connection);
			if (g_Limits.maxConnections == 0 && g_Limits.maxConnectionsPerAddress == 0) break;

			// Counting this one
			uint32_t accepted = 0;
			uint32_t fromAddress = 0;
			for (const auto* other = connection->mgr->conns; other; other = other->next) {
				if (!other->is_accepted || other->is_closing) continue;
				accepted++;
				if (IsSameAddress(other->rem, connection->rem)) fromAddress++;
			}
			if ((g_Limits.maxConnections != 0 && accepted > g_Limits.maxConnections)
				|| (g_Limits.maxConnectionsPerAddress != 0 && fromAddress > g_Limits.maxConnectionsPerAddress)) {
				LOG_DEBUG("Closing a web connection from %d.%d.%d.%d: %u are open, %u from it", MG_IPADDR_PARTS(&connection->rem.ip), accepted - 1, fromAddress - 1);
				connection->is_closing = 1;
			}
			break;
		}
		case MG_EV_READ:
			MarkActive(connection);
			// After mongoose took the whole requests out, so this is what it holds of unfinished ones
			if (g_Limits.maxRequestSize != 0 && connection->recv.len > g_Limits.maxRequestSize) {
				LOG_DEBUG("Closing a web connection from %d.%d.%d.%d: it sent %llu bytes of requests", MG_IPADDR_PARTS(&connection->rem.ip), static_cast<uint64_t>(connection->recv.len));
				connection->is_closing = 1;
			}
			break;
		case MG_EV_WRITE:
			MarkActive(connection);
			break;
		case MG_EV_POLL:
			if (g_Limits.idleTimeoutMs != 0 && connection->is_accepted && !connection->is_websocket && IsIdle(connection)) {
				connection->is_closing = 1;
			}
			break;
		case MG_EV_CLOSE:
			g_LastActive.erase(connection->id);
			break;
		case MG_EV_HTTP_MSG: {
			// A request that ends in the read that crossed the limit is handled before MG_EV_READ sees it
			const auto* const request = static_cast<mg_http_message*>(message_data);
			if (g_Limits.maxRequestSize != 0 && request->message.len > g_Limits.maxRequestSize) {
				LOG_DEBUG("Closing a web connection from %d.%d.%d.%d: it sent a %llu byte request", MG_IPADDR_PARTS(&connection->rem.ip), static_cast<uint64_t>(request->message.len));
				connection->is_closing = 1;
				break;
			}
			// Checked before answering, so the replies it can make pile up stay bounded. Not replying stops mongoose from handling its other requests.
			if (g_Limits.maxQueuedReplySize != 0 && connection->send.len > g_Limits.maxQueuedReplySize) {
				LOG_DEBUG("Closing a web connection from %d.%d.%d.%d: it isn't reading %llu bytes of replies", MG_IPADDR_PARTS(&connection->rem.ip), static_cast<uint64_t>(connection->send.len));
				connection->is_closing = 1;
				break;
			}
			if (!TakeRequest(connection)) {
				LOG_DEBUG("Too many web requests from %d.%d.%d.%d", MG_IPADDR_PARTS(&connection->rem.ip));
				mg_http_reply(connection, static_cast<int>(eHTTPStatusCode::TOO_MANY_REQUESTS), "", "");
				break;
			}
			HandleHTTPMessage(connection, static_cast<mg_http_message*>(message_data));
			break;
		}
		case MG_EV_WS_MSG:
			if (g_PathHandlersOnly) break;
			HandleWSMessage(connection, static_cast<mg_ws_message*>(message_data));
			break;
		default:
			break;
	}
}

// Redirect mongoose logs to our logger
static void DLOG(char ch, void *param) {
	static char buf[256]{};
	static size_t len{};
	if (ch != '\n') buf[len++] = ch; // we provide the newline in our logger
	if (ch == '\n' || len >= sizeof(buf)) {
		if (Game::logger) LOG_DEBUG("%.*s", static_cast<int>(len), buf);
		len = 0;
	}
}

void Web::RegisterHTTPRoute(HTTPRoute route) {
	if (!Game::web.enabled) {
		LOG_DEBUG("Failed to register HTTP route %s: web server not enabled", route.path.c_str());
		return;
	}
	if (g_PathHandlersOnly) {
		LOG("Refused to register HTTP route %s: this web server only serves its path handlers", route.path.c_str());
		return;
	}

	auto [_, success] = g_HTTPRoutes.try_emplace({ route.method, route.path }, route);
	if (!success) {
		LOG_DEBUG("Failed to register HTTP route %s", route.path.c_str());
	} else {
		LOG_DEBUG("Registered HTTP route %s", route.path.c_str());
	}
}

void Web::RegisterHTTPPathHandler(const eHTTPMethod method, HTTPPathHandler handler) {
	if (!Game::web.enabled) {
		LOG_DEBUG("Failed to register an HTTP path handler: web server not enabled");
		return;
	}

	g_HTTPPathHandlers.emplace_back(method, std::move(handler));
}

void Web::SetConnectionLimits(const WebConnectionLimits& limits) {
	g_Limits = limits;
}

void Web::RegisterWSEvent(WSEvent event) {
	if (!Game::web.enabled) {
		LOG_DEBUG("Failed to register WS event %s: web server not enabled", event.name.c_str());
		return;
	}
	if (g_PathHandlersOnly) {
		LOG("Refused to register WS event %s: this web server only serves its path handlers", event.name.c_str());
		return;
	}

	auto [_, success] = g_WSEvents.try_emplace(event.name, event);
	if (!success) {
		LOG_DEBUG("Failed to register WS event %s", event.name.c_str());
	} else {
		LOG_DEBUG("Registered WS event %s", event.name.c_str());
	}
}

void Web::RegisterWSSubscription(const std::string& subscription) {
	if (!Game::web.enabled) {
		LOG_DEBUG("Failed to register WS subscription %s: web server not enabled", subscription.c_str());
		return;
	}
	if (g_PathHandlersOnly) {
		LOG("Refused to register WS subscription %s: this web server only serves its path handlers", subscription.c_str());
		return;
	}

	// check that subsction is not already in the vector
	auto subItr = std::ranges::find(g_WSSubscriptions, subscription);
	if (subItr != g_WSSubscriptions.end()) {
		LOG_DEBUG("Failed to register WS subscription %s: duplicate", subscription.c_str());
	} else {
		LOG_DEBUG("Registered WS subscription %s", subscription.c_str());
		g_WSSubscriptions.push_back(subscription);
	}
}

Web::Web() {
	mg_log_set_fn(DLOG, NULL); // Redirect logs to our logger
	mg_log_set(MG_LL_DEBUG);
	mg_mgr_init(&mgr); // Initialize event manager
}

Web::~Web() {
	// Destroyed at exit, after the logger may be deleted and after this file's other globals are destroyed:
	// mongoose's last log and the close events of its connections must reach neither
	enabled = false;
	mg_log_set(MG_LL_NONE);
	mg_mgr_free(&mgr);
}

bool Web::Startup(const std::string& listen_ip, const uint32_t listen_port, const bool pathHandlersOnly) {

	// Make listen address
	const std::string listen_address = "http://" + listen_ip + ":" + std::to_string(listen_port);
	LOG("Starting web server on %s", listen_address.c_str());

	// Create HTTP listener
	if (!mg_http_listen(&mgr, listen_address.c_str(), HandleMessages, NULL)) {
		LOG("Failed to create web server listener on %s", listen_address.c_str());
		return false;
	}

	// Set enabled flag
	Game::web.enabled = true;
	g_PathHandlersOnly = pathHandlersOnly;
	if (g_PathHandlersOnly) return true;

	// Core WebSocket Events
	Game::web.RegisterWSEvent({
		.name = "subscribe",
		.handle = HandleWSSubscribe
	});

	Game::web.RegisterWSEvent({
		.name = "unsubscribe",
		.handle = HandleWSUnsubscribe
	});

	Game::web.RegisterWSEvent({
		.name = "getSubscriptions",
		.handle = HandleWSGetSubscriptions
	});

	return true;
}

void Web::ReceiveRequests(const int32_t timeoutMs) {
	mg_mgr_poll(&mgr, timeoutMs);
}

void Web::SendWSMessage(const std::string subscription, json& data) {
	if (!Game::web.enabled) return; // don't attempt to send if web is not enabled

	// find subscription
	auto subItr = std::ranges::find(g_WSSubscriptions, subscription);
	if (subItr == g_WSSubscriptions.end()) {
		LOG_DEBUG("Failed to send WS message: subscription %s not found", subscription.c_str());
		return;
	}
	// tell it the event type
	data["event"] = subscription;
	auto index = std::distance(g_WSSubscriptions.begin(), subItr);
	for (auto *wc = Game::web.mgr.conns; wc != NULL; wc = wc->next) {
		if (wc->is_websocket && wc->data[index] == SubscriptionStatus::SUBSCRIBED) {
			mg_ws_send(wc, data.dump().c_str(), data.dump().size(), WEBSOCKET_OP_TEXT);
		}
	}
}

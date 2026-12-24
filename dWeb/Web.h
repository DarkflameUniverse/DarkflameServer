#ifndef __WEB_H__
#define __WEB_H__

#include <functional>
#include <string>
#include <string_view>
#include <optional>
#include "mongoose.h"
#include "json_fwd.hpp"
#include "eHTTPStatusCode.h"

// Forward declarations for game namespace
// so that we can access the data anywhere
class Web;
namespace Game {
	extern Web web;
}

enum class eHTTPMethod;

// Forward declaration for mongoose manager
typedef struct mg_mgr mg_mgr;

// For passing HTTP messages between functions
struct HTTPReply {
	eHTTPStatusCode status = eHTTPStatusCode::NOT_FOUND;
	std::string message = "{\"error\":\"Not Found\"}";
	// Anything but JSON is sent as it is, so message may hold binary data
	std::string contentType = "application/json";
};

// Limits for a web server anyone can reach. 0 for no limit
struct WebConnectionLimits {
	// The most connections open at once. Any more are closed when accepted.
	uint32_t maxConnections{};
	// The most connections open at once from one address, so one client can't take all of them
	uint32_t maxConnectionsPerAddress{};
	// How long a connection may send and receive nothing before it is closed. WebSockets are kept open.
	uint64_t idleTimeoutMs{};
	// The most bytes of unanswered requests a connection may send. It is closed when it sends more.
	size_t maxRequestSize{};
	// The requests one address may make at once, answered with 429 Too Many Requests past it
	uint32_t requestBurstPerAddress{};
	// How fast an address may make requests once it used its burst
	uint32_t requestsPerSecondPerAddress{};
	// The most bytes of replies a connection may have waiting to be sent when it makes another request.
	// It is closed when it has more, since it is sending requests without reading the replies.
	size_t maxQueuedReplySize{};
};

// Handles requests whose paths no route matches exactly, such as paths with ids in them.
// Returns false when the path is not one it handles.
using HTTPPathHandler = std::function<bool(HTTPReply&, std::string_view uri)>;

// HTTP route structure
// This structure is used to register HTTP routes
// with the server. Each route has a path, method, and a handler function
// that will be called when the route is matched.
struct HTTPRoute {
	std::string path;
	eHTTPMethod method;
	std::function<void(HTTPReply&, const std::string&)> handle;
};

// WebSocket event structure
// This structure is used to register WebSocket events
// with the server. Each event has a name and a handler function
// that will be called when the event is triggered.
struct WSEvent {
	std::string name;
	std::function<void(mg_connection*, nlohmann::json)> handle;
};

// Subscription status for WebSocket clients
enum SubscriptionStatus {
	UNSUBSCRIBED = 0,
	SUBSCRIBED = 1
};

class Web {
public:
	// Constructor
	Web();
	// Destructor
	~Web();
	// Handle incoming messages, waiting at most timeoutMs for one
	void ReceiveRequests(const int32_t timeoutMs = 15);
	/**
	 * Start the web server
	 * @param pathHandlersOnly Serve nothing but the path handlers: no routes, WebSockets or WebSocket events can be registered
	 * or reached, and anything the handlers don't answer is an empty 404 that tells nothing about the server
	 * @return Whether the server started successfully
	 */
	bool Startup(const std::string& listen_ip, const uint32_t listen_port, const bool pathHandlersOnly = false);
	// Register HTTP route to be handled by the server
	void RegisterHTTPRoute(HTTPRoute route);
	// Register a handler for the requests of a method whose paths no route matches exactly
	void RegisterHTTPPathHandler(const eHTTPMethod method, HTTPPathHandler handler);
	// Limits the connections of a server anyone can reach
	void SetConnectionLimits(const WebConnectionLimits& limits);
	// Register WebSocket event to be handled by the server
	void RegisterWSEvent(WSEvent event);
	// Register WebSocket subscription to be handled by the server
	void RegisterWSSubscription(const std::string& subscription);
	// Returns if the web server is enabled
	bool IsEnabled() const { return enabled; };
	// Send a message to all connected WebSocket clients that are subscribed to the given topic
	void static SendWSMessage(std::string sub, nlohmann::json& message);
private:
	// mongoose manager
	mg_mgr mgr;
	// If the web server is enabled
	bool enabled = false;
};

#endif // !__WEB_H__

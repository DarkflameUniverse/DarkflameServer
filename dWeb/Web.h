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
	// Start the web server
	// Returns true if the server started successfully
	bool Startup(const std::string& listen_ip, const uint32_t listen_port);
	// Register HTTP route to be handled by the server
	void RegisterHTTPRoute(HTTPRoute route);
	// Register a handler for the requests of a method whose paths no route matches exactly
	void RegisterHTTPPathHandler(const eHTTPMethod method, HTTPPathHandler handler);
	/**
	 * Limits the connections of a server anyone can reach
	 * @param maxConnections The most connections open at once, 0 for no limit. Any more are closed when accepted.
	 * @param idleTimeoutMs How long a connection may send and receive nothing before it is closed, 0 to keep it open. WebSockets are kept open.
	 */
	void SetConnectionLimits(const uint32_t maxConnections, const uint64_t idleTimeoutMs);
	// Whether GET /ws upgrades to a WebSocket, which it does unless turned off
	void SetWebSocketsEnabled(const bool webSocketsEnabled);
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

#pragma once

#include "table_manager.hpp"
#include "websocket_session.hpp"
#include "connection_manager.hpp"
#include "player_state.hpp"
#include "../common/json_serialization.hpp"
#include <memory>
#include <unordered_map>
#include <mutex>
#include <boost/asio.hpp>
#include <boost/asio/steady_timer.hpp>

namespace beast = boost::beast;
namespace websocket = beast::websocket;
namespace net = boost::asio;
using tcp = net::ip::tcp;

class GameSession : public std::enable_shared_from_this<GameSession> {
public:
    GameSession(boost::asio::io_context& ioc,
                int action_timeout_ms = common::constants::ACTION_TIMEOUT_MS,
                int disconnect_grace_time_ms = common::constants::DISCONNECT_GRACE_TIME_MS,
                int removal_timeout_ms = common::constants::REMOVAL_TIMEOUT_MS);
    virtual ~GameSession();

    // Handle incoming message from a WebSocket connection
    void handleMessage(const std::string& message, std::shared_ptr<WebSocketSession> session);

    // Send welcome message to a newly connected client
    void sendWelcome(std::shared_ptr<WebSocketSession> session);

    // Send hand_started message to all connected clients
    void broadcastHandStarted();

    // Send action_request to specific player
    void sendActionRequest(const std::string& player_id);

    // Send action_applied to all clients
    void broadcastActionApplied(const std::string& player_id, const std::string& action, int amount);

    // Send hand_completed to all clients
    void broadcastHandCompleted(const Hand* hand_override = nullptr);

    // Register a WebSocket session for a player
    void registerSession(const std::string& player_id, std::shared_ptr<WebSocketSession> session);

    // Remove a session (on disconnect)
    void removeSession(const std::string& player_id);

    // Handle WebSocket disconnection
    void onDisconnect(std::shared_ptr<WebSocketSession> session);

private:
    TableManager table_manager_;
    mutable std::mutex sessions_mutex_;
    std::unordered_map<std::string, std::shared_ptr<WebSocketSession>> player_sessions_;
    std::unordered_map<std::shared_ptr<WebSocketSession>, std::string> session_to_player_;

    // Timeout configuration (milliseconds)
    int action_timeout_ms_;
    int disconnect_grace_time_ms_;
    int removal_timeout_ms_;

    // Disconnection and timeout handling
    boost::asio::io_context& ioc_;
    ConnectionManager connection_manager_;
    PlayerStateManager player_state_manager_;
    std::shared_ptr<boost::asio::steady_timer> action_timer_;
    std::string action_timeout_player_id_;
    std::size_t announced_community_cards_ = 0;

    // Generate a unique player ID for new connections
    std::string generatePlayerId();

    // Handle specific message types
    void handleJoin(const nlohmann::json& payload, std::shared_ptr<WebSocketSession> session);
    void handleAction(const nlohmann::json& payload, std::shared_ptr<WebSocketSession> session);
    void handlePing(std::shared_ptr<WebSocketSession> session);
    void handleTopUp(const nlohmann::json& payload, std::shared_ptr<WebSocketSession> session);

    // Send JSON message to a session
    void sendJson(std::shared_ptr<WebSocketSession> session, const nlohmann::json& json);

    // Broadcast JSON message to all connected sessions
    void broadcastJson(const nlohmann::json& json);

    // Broadcast player_removed message
    void broadcastPlayerRemoved(const std::string& player_id);

    // Broadcast player_reconnected message
    void broadcastPlayerReconnected(const std::string& player_id);

    // Broadcast community_cards_dealt for the first card_count community cards
    void broadcastCommunityCardsDealt(const std::string& round_name, std::size_t card_count);

    // Complete the post-action notification/hand-advancement flow
    void finalizeAction(const std::string& player_id, const std::string& action, int amount);

    // Enforce the advertised per-action timeout by folding the actor on expiry
    void startActionTimer(const std::string& player_id, const std::string& hand_id);
    void cancelActionTimer(const std::string& player_id = "");

    // Called when a disconnected player's grace period expires
    void onGraceTimerExpired(const std::string& player_id);

    // Start a new hand when both seats are occupied by active players
    void startNextHandIfReady();

    nlohmann::json createErrorResponse(const std::string& code, const std::string& message) const;
};

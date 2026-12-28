#include "game_session.hpp"
#include "player_action.hpp"
#include "../common/json_serialization.hpp"
#include "../core/hand_ranking.hpp"
#include "../common/uuid.hpp"
#include "../common/constants.hpp"
#include "../common/logging.hpp"
#include "../core/hand.hpp"
#include <boost/beast.hpp>
#include <iostream>

namespace beast = boost::beast;

GameSession::GameSession(boost::asio::io_context& ioc, int action_timeout_ms, int disconnect_grace_time_ms, int removal_timeout_ms)
    : action_timeout_ms_(action_timeout_ms),
      disconnect_grace_time_ms_(disconnect_grace_time_ms),
      removal_timeout_ms_(removal_timeout_ms),
      ioc_(ioc),
      connection_manager_(ioc),
      player_state_manager_(connection_manager_, table_manager_, disconnect_grace_time_ms, removal_timeout_ms, nullptr)
{
    player_state_manager_.setRemovalCallback([this](const std::string& player_id) {
        broadcastPlayerRemoved(player_id);
    });
}

nlohmann::json GameSession::createErrorResponse(const std::string& code, const std::string& message) const
{
    const Hand* hand = table_manager_.getCurrentHand();
    common::log::log(common::log::Level::WARN, "Error response: " + code + " - " + message + " (current hand: " + (hand ? hand->id : "none") + ")");
    return {
        {"type", "error"},
        {"payload", {
            {"code", code},
            {"message", message}
        }}
    };
}

void GameSession::handleMessage(const std::string& message, std::shared_ptr<WebSocketSession> session)
{
    if (!session) {
        common::log::log(common::log::Level::ERROR, "handleMessage: null session");
        return;
    }

    try
    {
        nlohmann::json json = nlohmann::json::parse(message);
        if (!json.contains("type")) {
            sendJson(session, createErrorResponse("invalid_json", "Missing 'type' field"));
            return;
        }
        if (!json.contains("payload")) {
            sendJson(session, createErrorResponse("invalid_json", "Missing 'payload' field"));
            return;
        }
        std::string type = json.at("type").get<std::string>();

        if (type == "join")
        {
            handleJoin(json.at("payload"), session);
        }
        else if (type == "action")
        {
            handleAction(json.at("payload"), session);
        }
        else if (type == "ping")
        {
            handlePing(session);
        }
        else if (type == "top_up")
        {
            handleTopUp(json.at("payload"), session);
        }
        else
        {
            sendJson(session, createErrorResponse("invalid_message_type", "Unknown message type"));
        }
    }
    catch (const nlohmann::json::exception& e)
    {
        sendJson(session, createErrorResponse("invalid_json", "Failed to parse JSON"));
    }
    catch (const std::exception& e)
    {
        common::log::log(common::log::Level::ERROR, "handleMessage exception: " + std::string(e.what()));
        sendJson(session, createErrorResponse("internal_error", "Internal server error"));
    }
}

void GameSession::sendWelcome(std::shared_ptr<WebSocketSession> session)
{
    if (!session) {
        common::log::log(common::log::Level::ERROR, "sendWelcome: null session");
        return;
    }

    std::string player_id = generatePlayerId();
    registerSession(player_id, session);

    common::log::log(common::log::Level::INFO, "Welcome sent to player_id: " + player_id);

    nlohmann::json welcome = {
        {"type", "welcome"},
        {"payload", {
            {"player_id", player_id},
            {"table", {
                {"seat_1", nullptr},
                {"seat_2", nullptr},
                {"current_hand", nullptr},
                {"pot", 0},
                {"community_cards", nlohmann::json::array()},
                {"dealer_button_position", common::constants::DEFAULT_DEALER_POSITION}
            }}
        }}
    };
    sendJson(session, welcome);
}

void GameSession::broadcastHandStarted()
{
    const Hand* hand = table_manager_.getCurrentHand();
    if (!hand) {
        common::log::log(common::log::Level::ERROR, "broadcastHandStarted: no current hand");
        return;
    }

    const Table& table = table_manager_.getTable();

    // Determine small blind and big blind amounts (fixed per spec)
    int small_blind = common::constants::SMALL_BLIND;
    int big_blind = common::constants::BIG_BLIND;

    // Determine current player to act ID
    std::string current_player_id = "";
    if (hand->current_player_to_act)
    {
        current_player_id = hand->current_player_to_act->id;
    }

    // Send personalized message to each player (only their own hole cards)
    for (Player* player : hand->players)
    {
        if (!player) {
            common::log::log(common::log::Level::WARN, "broadcastHandStarted: null player in hand->players");
            continue;
        }

        // Build player info for this specific player
        nlohmann::json players_array = nlohmann::json::array();
        for (Player* p : hand->players)
        {
            if (!p) continue;
            nlohmann::json player_json;
            player_json["player_id"] = p->id;
            player_json["stack"] = p->stack;
            
            // Only include hole cards for the recipient player (security: don't leak opponent cards)
            nlohmann::json cards_json = nlohmann::json::array();
            if (p->id == player->id) {
                for (const Card& card : p->hole_cards)
                {
                    cards_json.push_back(card.toString());
                }
            }
            player_json["hole_cards"] = cards_json;
            players_array.push_back(player_json);
        }

        nlohmann::json payload = {
            {"hand_id", hand->id},
            {"players", players_array},
            {"small_blind", small_blind},
            {"big_blind", big_blind},
            {"dealer_position", table.dealer_button_position},
            {"current_player_to_act", current_player_id},
            {"min_raise", hand->min_raise}
        };

        nlohmann::json message = {
            {"type", "hand_started"},
            {"payload", payload}
        };

        std::shared_ptr<WebSocketSession> session;
        {
            std::lock_guard<std::mutex> lock(sessions_mutex_);
            auto it = player_sessions_.find(player->id);
            if (it != player_sessions_.end())
            {
                session = it->second;
            }
        }
        if (session)
        {
            sendJson(session, message);
        }
    }
}

void GameSession::sendActionRequest(const std::string& player_id)
{
    const Hand* hand = table_manager_.getCurrentHand();
    if (!hand) {
        common::log::log(common::log::Level::ERROR, "sendActionRequest: no current hand");
        return;
    }

    auto player = table_manager_.getPlayer(player_id);
    if (!player) {
        common::log::log(common::log::Level::ERROR, "sendActionRequest: player not found: " + player_id);
        return;
    }

    // Log action request for timeout tracking
    player->last_action_timestamp = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());

    // Determine possible actions based on current betting state. The
    // amounts advertised here must be ones validateAction will accept,
    // including a short all-in call for less than the amount owed.
    auto options = player_action::computeActionOptions(*hand, *player);
    nlohmann::json possible_actions = nlohmann::json::array();
    for (const auto& action : options.possible_actions) {
        possible_actions.push_back(action);
    }
    int call_amount = options.call_amount;
    int min_raise_additional = options.min_raise;
    int max_raise_additional = options.max_raise;

    // Timeout (configurable, default 30 seconds)
    int timeout_ms = action_timeout_ms_;

    nlohmann::json payload = {
        {"hand_id", hand->id},
        {"possible_actions", possible_actions},
        {"call_amount", call_amount},
        {"min_raise", min_raise_additional},
        {"max_raise", max_raise_additional},
        {"timeout_ms", timeout_ms}
    };

    nlohmann::json message = {
        {"type", "action_request"},
        {"payload", payload}
    };

    // Send to specific player
    std::shared_ptr<WebSocketSession> session;
    {
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        auto session_it = player_sessions_.find(player_id);
        if (session_it != player_sessions_.end())
        {
            session = session_it->second;
        }
    }
    if (session)
    {
        sendJson(session, message);
    }
}

void GameSession::broadcastActionApplied(const std::string& player_id, const std::string& action, int amount)
{
    const Hand* hand = table_manager_.getCurrentHand();
    if (!hand) {
        common::log::log(common::log::Level::ERROR, "broadcastActionApplied: no current hand");
        return;
    }

    // Find player
    auto player = table_manager_.getPlayer(player_id);
    if (!player) {
        common::log::log(common::log::Level::ERROR, "broadcastActionApplied: player not found: " + player_id);
        return;
    }

    // Determine next player to act
    std::string next_player_id = "";
    if (hand->current_player_to_act)
    {
        next_player_id = hand->current_player_to_act->id;
    }

    nlohmann::json payload = {
        {"hand_id", hand->id},
        {"player_id", player_id},
        {"action", action},
        {"amount", amount},
        {"new_stack", player->stack},
        {"pot", hand->pot},
        {"next_player_to_act", next_player_id}
    };

    nlohmann::json message = {
        {"type", "action_applied"},
        {"payload", payload}
    };

    broadcastJson(message);
}

void GameSession::broadcastHandCompleted(const Hand* hand_override)
{
    const Hand* hand = hand_override ? hand_override : table_manager_.getCurrentHand();
    if (!hand) {
        common::log::log(common::log::Level::ERROR, "broadcastHandCompleted: no current hand");
        return;
    }

    nlohmann::json winners = nlohmann::json::array();
    nlohmann::json pot_distribution = nlohmann::json::array();
    nlohmann::json updated_stacks = nlohmann::json::object();
    nlohmann::json side_pots_json = nlohmann::json::array();

    // Compute total pot (main + side pots)
    int total_pot = hand->pot;
    for (const SidePot& side_pot : hand->side_pots) {
        total_pot += side_pot.amount;
    }

    // Determine winners (use hand->winners if populated, else compute)
    std::vector<Player*> win_players = hand->winners;
    if (win_players.empty()) {
        win_players = poker::determineWinners(*hand);
    }
    // Sort winners by seat (ascending = button order) for consistent odd-chip
    // distribution matching pot.cpp distributePot.
    std::sort(win_players.begin(), win_players.end(),
        [](const Player* a, const Player* b) { return a->seat < b->seat; });

    // Prepare winners array and pot distribution (main pot + side pots)
    if (!win_players.empty() && total_pot > 0) {
        // Main pot distribution uses hand->pot (the main pot only);
        // side pots are distributed separately below, so using
        // total_pot here would double count the side pot chips.
        int main_pot = hand->pot;
        int remainder = main_pot % win_players.size();
        int share = (main_pot - remainder) / win_players.size();
        // Compute each winner's hand rank from hole cards + community cards
        // (guard against evaluate throwing when fewer than 5 cards, e.g. fold-to-win).
        auto winner_hand_rank = [&](Player* winner) -> std::string {
            std::vector<Card> all_cards = winner->hole_cards;
            all_cards.insert(all_cards.end(), hand->community_cards.begin(), hand->community_cards.end());
            if (all_cards.size() < 5) {
                return "unknown";
            }
            HandRank rank = HandRanking::evaluate(all_cards);
            return HandRanking::rankToString(rank);
        };
        for (size_t i = 0; i < win_players.size(); ++i) {
            Player* winner = win_players[i];
            if (!winner) {
                common::log::log(common::log::Level::WARN, "broadcastHandCompleted: null winner in win_players");
                continue;
            }
            int amount = share + (i < static_cast<size_t>(remainder) ? 1 : 0);
            // Winner entry
            nlohmann::json winner_json = {
                {"player_id", winner->id},
                {"amount_won", amount},
                {"hand_rank", winner_hand_rank(winner)}
            };
            winners.push_back(winner_json);
            // Pot distribution entry for main pot
            nlohmann::json dist_json = {
                {"pot_index", 0},
                {"winner_id", winner->id},
                {"amount", amount}
            };
            pot_distribution.push_back(dist_json);
        }

        // Side pot distributions
        // Build side pots array for explicit side pot information
        int side_pot_index = 1;
        for (const SidePot& side_pot : hand->side_pots) {
            if (side_pot.amount == 0) {
                side_pot_index++;
                continue;
            }
            std::vector<Player*> eligible_winners;
            for (Player* winner : win_players) {
                if (!winner) continue;
                if (std::find(side_pot.eligible_players.begin(), side_pot.eligible_players.end(), winner) != side_pot.eligible_players.end()) {
                    eligible_winners.push_back(winner);
                }
            }
            const std::vector<Player*>& recipients = eligible_winners.empty() ? side_pot.eligible_players : eligible_winners;
            if (recipients.empty()) {
                side_pot_index++;
                continue;
            }
            int share = side_pot.amount / static_cast<int>(recipients.size());
            int rem = side_pot.amount % static_cast<int>(recipients.size());
            // Distribute odd chips to earliest position (lowest seat number)
            std::vector<Player*> sorted_recipients = recipients;
            std::sort(sorted_recipients.begin(), sorted_recipients.end(),
                [](const Player* a, const Player* b) { return a->seat < b->seat; });
            size_t r_idx = 0;
            for (Player* recipient : sorted_recipients) {
                int amount = share + (static_cast<int>(r_idx) < static_cast<int>(rem) ? 1 : 0);
                if (amount > 0) {
                    nlohmann::json dist_json = {
                        {"pot_index", side_pot_index},
                        {"winner_id", recipient->id},
                        {"amount", amount}
                    };
                    pot_distribution.push_back(dist_json);

                    nlohmann::json winner_json = {
                        {"player_id", recipient->id},
                        {"amount_won", amount},
                        {"hand_rank", winner_hand_rank(recipient)}
                    };
                    winners.push_back(winner_json);
                }
                r_idx++;
            }
            // Add side pot description
            nlohmann::json side_pot_entry;
            side_pot_entry["pot_index"] = side_pot_index;
            side_pot_entry["amount"] = side_pot.amount;
            // Collect seat positions of eligible players for odd-chip distribution
            std::vector<int> eligible_seats;
            for (Player* p : side_pot.eligible_players) {
                if (p) eligible_seats.push_back(p->seat);
            }
            std::sort(eligible_seats.begin(), eligible_seats.end());
            side_pot_entry["eligible_seats"] = eligible_seats;
            side_pots_json.push_back(side_pot_entry);
            side_pot_index++;
        }
    }

    // Updated stacks (current stack of each player)
    for (Player* player : hand->players) {
        if (player) {
            updated_stacks[player->id] = player->stack;
        } else {
            common::log::log(common::log::Level::WARN, "broadcastHandCompleted: null player in hand->players");
        }
    }

    nlohmann::json payload = {
        {"hand_id", hand->id},
        {"winners", winners},
        {"pot_distribution", pot_distribution},
        {"side_pots", side_pots_json},
        {"updated_stacks", updated_stacks}
    };

    nlohmann::json message = {
        {"type", "hand_completed"},
        {"payload", payload}
    };

    broadcastJson(message);
}

void GameSession::broadcastPlayerRemoved(const std::string& player_id)
{
    auto player = table_manager_.getPlayer(player_id);
    if (!player) {
        common::log::log(common::log::Level::ERROR, "broadcastPlayerRemoved: player not found: " + player_id);
        return;
    }
    nlohmann::json payload = {
        {"player_id", player_id},
        {"seat", player->seat}
    };
    nlohmann::json message = {
        {"type", "player_removed"},
        {"payload", payload}
    };
    broadcastJson(message);
}

void GameSession::broadcastPlayerReconnected(const std::string& player_id)
{
    nlohmann::json payload = {
        {"player_id", player_id}
    };
    nlohmann::json message = {
        {"type", "player_reconnected"},
        {"payload", payload}
    };
    broadcastJson(message);
}

void GameSession::broadcastCommunityCardsDealt()
{
    const Hand* hand = table_manager_.getCurrentHand();
    if (!hand) {
        common::log::log(common::log::Level::ERROR, "broadcastCommunityCardsDealt: no current hand");
        return;
    }

    nlohmann::json cards_json = nlohmann::json::array();
    for (const Card& card : hand->community_cards) {
        cards_json.push_back(card.toString());
    }

    // Determine round name from the current betting round (the round whose
    // cards were just dealt), not last_advanced_round (the round being left).
    // Preflop advances to the flop, so when the flop cards are dealt the
    // current round is FLOP and the name must be "flop" per the contract.
    std::string round_name;
    switch (hand->current_betting_round) {
        case BettingRound::FLOP: round_name = "flop"; break;
        case BettingRound::TURN: round_name = "turn"; break;
        case BettingRound::RIVER: round_name = "river"; break;
        default: round_name = "unknown"; break;
    }

    // Determine next player to act
    std::string next_player_id = "";
    if (hand->current_player_to_act) {
        next_player_id = hand->current_player_to_act->id;
    }

    nlohmann::json payload = {
        {"hand_id", hand->id},
        {"round", round_name},
        {"cards", cards_json},
        {"pot", hand->pot},
        {"next_player_to_act", next_player_id}
    };
 
    nlohmann::json message = {
        {"type", "community_cards_dealt"},
        {"payload", payload}
    };
 
    broadcastJson(message);
}

void GameSession::registerSession(const std::string& player_id, std::shared_ptr<WebSocketSession> session)
{
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    player_sessions_[player_id] = session;
    session_to_player_[session] = player_id;
}

void GameSession::removeSession(const std::string& player_id)
{
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    auto it = player_sessions_.find(player_id);
    if (it != player_sessions_.end())
    {
        session_to_player_.erase(it->second);
        player_sessions_.erase(it);
    }
}

void GameSession::onDisconnect(std::shared_ptr<WebSocketSession> session)
{
    if (!session) {
        common::log::log(common::log::Level::ERROR, "onDisconnect: null session");
        return;
    }

    std::string player_id;
    {
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        auto it = session_to_player_.find(session);
        if (it == session_to_player_.end())
        {
            return;
        }
        player_id = it->second;
    }

    removeSession(player_id);

    auto player = table_manager_.getPlayer(player_id);
    if (!player)
    {
        return;
    }

    common::log::log(common::log::Level::INFO, "Player disconnected: " + player_id + " (seat: " + std::to_string(player->seat) + " stack: " + std::to_string(player->stack) + ")");
    player_state_manager_.onDisconnect(*player);

    nlohmann::json payload = {
        {"player_id", player_id},
        {"remaining_grace_time_ms", disconnect_grace_time_ms_}
    };
    nlohmann::json message = {
        {"type", "player_disconnected"},
        {"payload", payload}
    };
    broadcastJson(message);
}

std::string GameSession::generatePlayerId()
{
    return common::uuid::generate();
}

void GameSession::handleJoin(const nlohmann::json& payload, std::shared_ptr<WebSocketSession> session)
{
    if (!session) {
        common::log::log(common::log::Level::ERROR, "handleJoin: null session");
        return;
    }

    if (!payload.contains("name")) {
        sendJson(session, createErrorResponse("invalid_input", "Missing 'name' field"));
        return;
    }
    std::string name = payload.at("name").get<std::string>();
    if (name.empty()) {
        sendJson(session, createErrorResponse("invalid_input", "Player name cannot be empty"));
        return;
    }
    if (name.length() > common::constants::MAX_NAME_LENGTH) {
        sendJson(session, createErrorResponse("invalid_input", "Player name too long"));
        return;
    }

    // Optional player_id for reconnection
    std::string provided_player_id;
    if (payload.contains("player_id"))
    {
        provided_player_id = std::move(payload.at("player_id").get<std::string>());
    }

    // If player_id provided, attempt reconnection
    if (!provided_player_id.empty())
    {
        auto player = table_manager_.getPlayer(provided_player_id);
        if (player && (player->connection_status == ConnectionStatus::DISCONNECTED ||
                       player->connection_status == ConnectionStatus::RECONNECTING))
        {
            {
                std::lock_guard<std::mutex> lock(sessions_mutex_);
                auto existing_session_it = player_sessions_.find(provided_player_id);
                if (existing_session_it != player_sessions_.end() && existing_session_it->second != session)
                {
                    sendJson(session, createErrorResponse("player_already_connected", "Player already connected with another session"));
                    return;
                }

                auto current_it = session_to_player_.find(session);
                if (current_it != session_to_player_.end())
                {
                    std::string old_player_id = current_it->second;
                    player_sessions_.erase(old_player_id);
                    session_to_player_.erase(current_it);
                }
                player_sessions_[provided_player_id] = session;
                session_to_player_[session] = provided_player_id;
            }

            // Cancel any disconnection timers
            connection_manager_.cancelTimers(provided_player_id);

            // Update player state
            player_state_manager_.onReconnect(*player);

            common::log::log(common::log::Level::INFO, "Player reconnected: " + provided_player_id);

            // Broadcast reconnection
            broadcastPlayerReconnected(provided_player_id);

            // Send join acknowledgment
            nlohmann::json response = {
                {"type", "join_ack"},
                {"payload", {
                    {"player_id", provided_player_id},
                    {"seat", player->seat}
                }}
            };
            sendJson(session, response);
            return;
        }
        // If player not found or not disconnected, fall through to new player logic
    }

    // Get player_id from session mapping (default welcome-assigned)
    std::string player_id;
    {
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        auto it = session_to_player_.find(session);
        if (it == session_to_player_.end())
        {
            sendJson(session, createErrorResponse("unauthorized", "Player not registered"));
            return;
        }
        player_id = it->second;
    }

    // Check if player already seated
    auto existing_player = table_manager_.getPlayer(player_id);
    if (existing_player != nullptr)
    {
        // Already seated, send success with current seat
        nlohmann::json response = {
            {"type", "join_ack"},
            {"payload", {
                {"player_id", player_id},
                {"seat", existing_player->seat}
            }}
        };
        sendJson(session, response);
        return;
    }

    // Determine empty seat (0 or 1)
    const Table& table = table_manager_.getTable();
    int seat = -1;
    if (table.seat_1 == nullptr)
    {
        seat = common::constants::SEAT_1;
    }
    else if (table.seat_2 == nullptr)
    {
        seat = common::constants::SEAT_2;
    }
    else
    {
        sendJson(session, createErrorResponse("table_full", "No empty seats available"));
        return;
    }

    // Create player object
    auto player = std::make_shared<Player>();
    player->id = player_id;
    player->name = name;
    player->stack = common::constants::STARTING_STACK;
    player->seat = seat;
    player->hole_cards.clear();
    player->connection_status = ConnectionStatus::CONNECTED;
    player->last_action_timestamp = 0;
    player->disconnected_at = std::nullopt;
    player->is_sitting_out = false;

    common::log::log(common::log::Level::INFO, "New player joined: " + name + " (player_id: " + player_id + ")");

    // Assign seat
    bool success = table_manager_.assignSeat(player, seat);
    if (!success)
    {
        sendJson(session, createErrorResponse("seat_unavailable", "Seat assignment failed"));
        return;
    }

    // Send join acknowledgment
    nlohmann::json response = {
        {"type", "join_ack"},
        {"payload", {
            {"player_id", player_id},
            {"seat", seat}
        }}
    };
    sendJson(session, response);

    // If both seats are now occupied, start a hand
    if (table_manager_.isReadyForHand())
    {
        if (table_manager_.startHand())
        {
            common::log::log(common::log::Level::INFO, "Hand started with both players");
            broadcastHandStarted();
            // Per contract, send an initial action_request to the first player
            // to act immediately after the hand starts (and broadcastHandStarted).
            const Hand* started_hand = table_manager_.getCurrentHand();
            if (started_hand && started_hand->current_player_to_act) {
                sendActionRequest(started_hand->current_player_to_act->id);
            }
        }
    }
}

void GameSession::handleAction(const nlohmann::json& payload, std::shared_ptr<WebSocketSession> session)
{
    if (!session) {
        common::log::log(common::log::Level::ERROR, "handleAction: null session");
        return;
    }

    if (!payload.contains("hand_id") || !payload.contains("action") || !payload.contains("amount")) {
        sendJson(session, createErrorResponse("invalid_input", "Missing required fields (hand_id, action, amount)"));
        return;
    }
    std::string hand_id = payload.at("hand_id").get<std::string>();
    std::string action = payload.at("action").get<std::string>();
    int amount = payload.at("amount").get<int>();

    if (action != "fold" && action != "call" && action != "raise") {
        sendJson(session, createErrorResponse("invalid_action", "Action must be fold, call, or raise"));
        return;
    }
    if (amount < 0) {
        sendJson(session, createErrorResponse("invalid_amount", "Amount cannot be negative"));
        return;
    }
    if (amount > common::constants::STARTING_STACK * common::constants::MAX_AMOUNT_MULTIPLIER) {
        sendJson(session, createErrorResponse("invalid_amount", "Amount exceeds maximum allowed"));
        return;
    }

    // Get player_id from session
    std::string player_id;
    {
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        auto it = session_to_player_.find(session);
        if (it == session_to_player_.end())
        {
            sendJson(session, createErrorResponse("unauthorized", "Player not registered"));
            return;
        }
        player_id = it->second;
    }

    // Validate hand_id matches current hand
    const Hand* current_hand = table_manager_.getCurrentHand();
    if (!current_hand || current_hand->id != hand_id)
    {
        sendJson(session, createErrorResponse("invalid_hand", "No active hand or hand mismatch"));
        return;
    }

    // Process action via table manager
    bool success = table_manager_.processPlayerAction(player_id, action, amount);
    if (!success)
    {
        common::log::log(common::log::Level::WARN, "Invalid action: " + action + " by player: " + player_id + " amount: " + std::to_string(amount));
        sendJson(session, createErrorResponse("invalid_action", "Action not allowed"));
        return;
    }

    common::log::log(common::log::Level::INFO, "Action processed: " + action + " by player: " + player_id + " amount: " + std::to_string(amount) + " hand_id: " + hand_id);

    // Action succeeded, broadcast action_applied
    broadcastActionApplied(player_id, action, amount);

    // Get current hand again after processing action
    const Hand* hand_after = table_manager_.getCurrentHand();

    // Check if betting round advanced and broadcast community cards dealt.
    // Only broadcast when the previous round had cards just dealt, i.e.,
    // last_advanced_round ∈ {PREFLOP, FLOP, TURN}. Broadcasting on river→showdown
    // (no cards dealt) or showdown would mislabel/misbroadcast.
    bool cards_dealt = false;
    if (hand_after &&
        (hand_after->last_advanced_round == BettingRound::PREFLOP ||
         hand_after->last_advanced_round == BettingRound::FLOP ||
         hand_after->last_advanced_round == BettingRound::TURN)) {
        cards_dealt = true;
    }
    if (hand_after && cards_dealt) {
        broadcastCommunityCardsDealt();
    }

    // Send action request to next player if hand not completed
    if (hand_after && !poker::isHandComplete(*hand_after) && hand_after->current_player_to_act)
    {
        sendActionRequest(hand_after->current_player_to_act->id);
    }

    // Check if hand is complete and distribute pot before broadcasting
    if (hand_after && poker::isHandComplete(*hand_after)) {
        common::log::log(common::log::Level::INFO, "Hand completed: " + hand_after->id);
        // Compute side pots on hand copy so they are available for broadcast
        Hand hand_copy = *hand_after;
        poker::calculateSidePots(hand_copy);
        table_manager_.endHand();
        broadcastHandCompleted(&hand_copy);
    }
}

void GameSession::handlePing(std::shared_ptr<WebSocketSession> session)
{
    if (!session) {
        common::log::log(common::log::Level::ERROR, "handlePing: null session");
        return;
    }
    nlohmann::json pong = {
        {"type", "pong"},
        {"payload", {}}
    };
    sendJson(session, pong);
}

void GameSession::handleTopUp(const nlohmann::json& payload, std::shared_ptr<WebSocketSession> session)
{
    (void)payload;
    if (!session) {
        common::log::log(common::log::Level::ERROR, "handleTopUp: null session");
        return;
    }

    // Get player_id from session
    std::string player_id;
    {
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        auto it = session_to_player_.find(session);
        if (it == session_to_player_.end())
        {
            sendJson(session, createErrorResponse("unauthorized", "Player not registered"));
            return;
        }
        player_id = it->second;
    }

    auto player = table_manager_.getPlayer(player_id);
    if (!player)
    {
        sendJson(session, createErrorResponse("player_not_found", "Player not seated at table"));
        return;
    }

    // Top up if needed
    player->topUp();

    // Send acknowledgment
    nlohmann::json ack = {
        {"type", "top_up_ack"},
        {"payload", {
            {"player_id", player_id},
            {"new_stack", player->stack}
        }}
    };
    sendJson(session, ack);
}

void GameSession::sendJson(std::shared_ptr<WebSocketSession> session, const nlohmann::json& json)
{
    if (!session) {
        common::log::log(common::log::Level::ERROR, "sendJson: null session");
        return;
    }
    session->send(json.dump());
}

void GameSession::broadcastJson(const nlohmann::json& json)
{
    std::string message = json.dump();
    std::vector<std::shared_ptr<WebSocketSession>> sessions_copy;
    {
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        sessions_copy.reserve(player_sessions_.size());
        for (const auto& pair : player_sessions_)
        {
            sessions_copy.push_back(pair.second);
        }
    }
    for (const auto& session : sessions_copy)
    {
        if (session)
        {
            session->send(message);
        }
    }
}
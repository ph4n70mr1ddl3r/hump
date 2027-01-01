#include "table_manager.hpp"
#include "../common/logging.hpp"
#include "../common/time.hpp"
#include "../core/deck.hpp"
#include "../core/hand.hpp"
#include "../core/pot.hpp"
#include "player_action.hpp"
#include "../common/constants.hpp"
#include "../common/uuid.hpp"
#include <stdexcept>
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <chrono>

TableManager::TableManager() {
    table_.id = common::uuid::generate();
    table_.seat_1 = nullptr;
    table_.seat_2 = nullptr;
    table_.current_hand = nullptr;
    table_.pot = 0;
    table_.community_cards.clear();
    table_.dealer_button_position = common::constants::DEFAULT_DEALER_POSITION;
    table_.state = TableState::WAITING_FOR_PLAYERS;
}

bool TableManager::assignSeat(std::shared_ptr<Player> player, int seat) {
    if (seat != common::constants::SEAT_1 && seat != common::constants::SEAT_2) {
        return false;
    }
    Player** target_seat = (seat == common::constants::SEAT_1) ? &table_.seat_1 : &table_.seat_2;
    if (*target_seat != nullptr) {
        return false; // seat already occupied
    }
    // Ensure player is not already seated
    for (const auto& p : players_) {
        if (p->id == player->id) {
            return false;
        }
    }
    player->seat = seat;
    players_.push_back(player);
    *target_seat = player.get();
    return true;
}

bool TableManager::removePlayer(const std::string& player_id) {
    auto it = std::find_if(players_.begin(), players_.end(),
        [&player_id](const std::shared_ptr<Player>& p) { return p->id == player_id; });
    if (it == players_.end()) {
        return false;
    }
    Player* player = it->get();
    if (table_.seat_1 == player) {
        table_.seat_1 = nullptr;
    } else if (table_.seat_2 == player) {
        table_.seat_2 = nullptr;
    }
    players_.erase(it);
    return true;
}

std::shared_ptr<Player> TableManager::getPlayer(const std::string& player_id) const {
    auto it = std::find_if(players_.begin(), players_.end(),
        [&player_id](const std::shared_ptr<Player>& p) { return p->id == player_id; });
    return (it != players_.end()) ? *it : nullptr;
}

std::shared_ptr<Player> TableManager::findPlayer(const std::string& player_id) const {
    return getPlayer(player_id);
}

bool TableManager::startHand() {
    if (!table_.isReadyForHand()) {
        return false;
    }
    if (table_.current_hand != nullptr) {
        return false; // hand already in progress
    }

    // Create new hand
    Hand hand;
    hand.id = "hand_" + common::uuid::generate();
    hand.table = &table_;
    hand.players = {table_.seat_1, table_.seat_2};
    hand.deck = Deck(); // Default constructor creates standard deck
    hand.deck.shuffle(); // Shuffle the deck
    hand.community_cards.clear();
    hand.pot = 0;
    hand.side_pots.clear();
    hand.current_betting_round = BettingRound::PREFLOP;
    hand.last_advanced_round = BettingRound::SHOWDOWN;
    // Determine dealer position (use table_.dealer_button_position)
    // For now, set current player to act as the small blind (acts first preflop)
    hand.current_player_to_act = (table_.dealer_button_position == 0) ? table_.seat_1 : table_.seat_2;
    // Minimum raise-to preflop is one big blind above the posted big blind.
    hand.min_raise = common::constants::BIG_BLIND * 2;
    hand.history.clear();
    hand.winners.clear();
    hand.completed_at = 0;

    // Initialize per-player betting state BEFORE storing
    hand.player_bets.resize(hand.players.size(), 0);
    hand.folded.resize(hand.players.size(), false);
    hand.has_acted.assign(hand.players.size(), false);

    // Store hand in unique_ptr and set table reference
    this->current_hand_ = std::make_unique<Hand>(hand);
    Hand* stored_hand = this->current_hand_.get();
    table_.current_hand = stored_hand;

    // Deal hole cards before posting blinds so a deck failure leaves stacks
    // and table state untouched.
    try {
        for (auto player : stored_hand->players) {
            player->hole_cards.clear();
            player->hole_cards.push_back(stored_hand->deck.deal());
            player->hole_cards.push_back(stored_hand->deck.deal());
        }
    } catch (const std::out_of_range& e) {
        common::log::log(common::log::Level::ERROR, std::string("Deck exhausted: ") + e.what());
        current_hand_.reset();
        table_.current_hand = nullptr;
        table_.state = TableState::WAITING_FOR_PLAYERS;
        return false;
    }

    // Post blinds - find indices for small blind and big blind players
    int small_blind_amount = common::constants::SMALL_BLIND;
    int big_blind_amount = common::constants::BIG_BLIND;

    // Determine small blind and big blind player indices based on dealer position.
    // Heads-up NLHE: the dealer button posts the small blind (acts first
    // preflop); the other player posts the big blind (acts first postflop).
    // seat_1 is the button when dealer_button_position == 0 (per data model).
    // dealer=0: small blind is seat_0 (index 0), big blind is seat_1 (index 1)
    // dealer=1: small blind is seat_1 (index 1), big blind is seat_0 (index 0)
    size_t small_blind_idx = (table_.dealer_button_position == 0) ? 0 : 1;
    size_t big_blind_idx = (table_.dealer_button_position == 0) ? 1 : 0;

    // Post small blind
    if (small_blind_idx < stored_hand->players.size() && stored_hand->players[small_blind_idx]) {
        Player* small_blind_player = stored_hand->players[small_blind_idx];
        int sb_amount = std::min(small_blind_player->stack, small_blind_amount);
        if (sb_amount > 0) {
            small_blind_player->stack -= sb_amount;
            stored_hand->pot += sb_amount;
            stored_hand->player_bets[small_blind_idx] = sb_amount;
        }
    }

    // Post big blind
    if (big_blind_idx < stored_hand->players.size() && stored_hand->players[big_blind_idx]) {
        Player* big_blind_player = stored_hand->players[big_blind_idx];
        int bb_amount = std::min(big_blind_player->stack, big_blind_amount);
        if (bb_amount > 0) {
            big_blind_player->stack -= bb_amount;
            stored_hand->pot += bb_amount;
            stored_hand->player_bets[big_blind_idx] = bb_amount;
        }
    }

    // Update table state
    table_.state = TableState::HAND_IN_PROGRESS;
    table_.community_cards.clear();
    table_.side_pots.clear();
    table_.pot = stored_hand->pot;

    return true;
}

void TableManager::endHand() {
    if (table_.current_hand == nullptr) {
        return;
    }
    Hand* hand = table_.current_hand;

    // Calculate side pots before determining winners
    poker::calculateSidePots(*hand);

    // Determine winners
    std::vector<Player*> winners = poker::determineWinners(*hand);
    hand->winners = winners;

    // Distribute pot (main pot and side pots)
    pot::distributePot(*hand, winners);

    // Top up players if needed (between hands)
    for (auto& player : players_) {
        player->topUp();
    }

    // Update table pot (should be zero after distribution)
    if (hand->pot != 0) {
        common::log::log(common::log::Level::WARN, "Pot not fully distributed after hand end: " + std::to_string(hand->pot));
    }
    for (const auto& side_pot : hand->side_pots) {
        if (side_pot.amount != 0) {
            common::log::log(common::log::Level::WARN, "Side pot not fully distributed after hand end: " + std::to_string(side_pot.amount));
        }
    }
    table_.pot = 0;

    // Set completion timestamp
    hand->completed_at = common::nowMs();

    // Clear current hand
    current_hand_.reset();
    table_.current_hand = nullptr;
    table_.state = TableState::WAITING_FOR_PLAYERS;
    table_.community_cards.clear();
    table_.side_pots.clear();
    // Rotate dealer button (2 seats: SEAT_1 and SEAT_2)
    table_.dealer_button_position = (table_.dealer_button_position + 1) % common::constants::NUM_SEATS;
}

bool TableManager::processPlayerAction(const std::string& player_id, const std::string& action, int amount) {
    Hand* hand = table_.current_hand;
    if (!hand) return false;

    auto player = findPlayer(player_id);
    if (!player) return false;

    // Validate and apply action using player_action module
    if (!player_action::validateAction(*hand, *player, action, amount))
    {
        return false;
    }

    if (!player_action::applyAction(*hand, *player, action, amount))
    {
        return false;
    }

    // Update table snapshot from hand state
    table_.pot = hand->pot;
    table_.community_cards = hand->community_cards;
    table_.side_pots = hand->side_pots;

    return true;
}

bool TableManager::foldPlayer(const std::string& player_id) {
    Hand* hand = table_.current_hand;
    if (!hand) return false;

    auto player = findPlayer(player_id);
    if (!player) return false;

    size_t player_index = hand->players.size();
    for (size_t i = 0; i < hand->players.size(); ++i) {
        if (hand->players[i] == player.get()) {
            player_index = i;
            break;
        }
    }
    if (player_index == hand->players.size()) return false;
    if (hand->folded.size() < hand->players.size()) {
        hand->folded.resize(hand->players.size(), false);
    }
    if (hand->folded[player_index]) return false;

    hand->folded[player_index] = true;

    ActionHistory entry;
    entry.player = player.get();
    entry.action = "fold";
    entry.amount = 0;
    entry.timestamp = common::nowMs();
    hand->history.push_back(entry);

    // Find the remaining active player(s)
    int active_players = 0;
    Player* next_player = nullptr;
    for (size_t i = 0; i < hand->players.size(); ++i) {
        if (!hand->folded[i] && hand->players[i]) {
            ++active_players;
            next_player = hand->players[i];
        }
    }

    if (active_players <= 1) {
        hand->last_advanced_round = BettingRound::SHOWDOWN;
        hand->current_player_to_act = nullptr;
    } else if (hand->current_player_to_act == player.get()) {
        hand->current_player_to_act = next_player;
    }
    table_.pot = hand->pot;
    table_.community_cards = hand->community_cards;
    table_.side_pots = hand->side_pots;
    return true;
}
#pragma once

#include "../card.hpp"
#include "../deck.hpp"
#include "table.hpp"
#include "player.hpp"
#include "../../common/constants.hpp"
#include <vector>
#include <string>
#include <cstdint>

// Forward declarations
class Player;
class Table;

enum class BettingRound {
    PREFLOP,
    FLOP,
    TURN,
    RIVER,
    SHOWDOWN
};

struct ActionHistory {
    Player* player;
    std::string action; // "fold", "call", "raise"
    int amount;
    uint64_t timestamp; // milliseconds since epoch
};

struct Hand {
    std::string id; // UUID
    Table* table; // reference to Table
    std::vector<Player*> players; // list of Player references participating
    Deck deck; // shuffled deck for this hand
    std::vector<Card> community_cards; // array of 0-5 cards
    int pot; // total chips in main pot
    std::vector<SidePot> side_pots; // list of side pots
    // Chips contributed by each player (aligned with players). Within a live
    // server hand this tracks the current betting round and is reset when a
    // round completes; side-pot calculation reads it as each player's
    // contribution.
    std::vector<int> player_bets;
    std::vector<bool> folded; // whether each player has folded (aligned with players)
    // Whether each player has acted at the current bet level (aligned with
    // players). Reset when a round advances or a full raise reopens action;
    // a short all-in raise does not reopen the action.
    std::vector<bool> has_acted;
    BettingRound current_betting_round;
    // Betting round most recently left by a round advance; SHOWDOWN when the
    // hand ended directly (fold-to-win or all-in runout) or no round has been
    // advanced yet.
    BettingRound last_advanced_round = BettingRound::SHOWDOWN;
    Player* current_player_to_act; // whose turn it is
    int min_raise; // minimum raise amount
    std::vector<ActionHistory> history;
    std::vector<Player*> winners; // populated at showdown
    uint64_t completed_at; // milliseconds since epoch when hand finished

    [[nodiscard]] bool isValid() const {
        return players.size() == 2 &&
               community_cards.size() <= 5 &&
               min_raise >= common::constants::BIG_BLIND;
    }

    [[nodiscard]] bool isBettingRoundComplete() const {
        if (players.empty() || folded.empty() || player_bets.empty()) {
            return false;
        }

        // Count active (non-folded) players
        int active_players = 0;
        for (size_t i = 0; i < players.size(); ++i) {
            if (i < folded.size() && !folded[i]) {
                active_players++;
            }
        }

        // If only one player remains, round is complete
        if (active_players <= 1) {
            return true;
        }

        // Check if all active players have acted and no one who can still
        // respond to the current bet owes chips.
        int target_bet = -1;
        for (size_t i = 0; i < players.size(); ++i) {
            if (i >= folded.size() || folded[i]) {
                continue;
            }
            if (i >= player_bets.size()) {
                return false;
            }

            const int bet = player_bets[i];
            if (target_bet == -1 || bet > target_bet) {
                target_bet = bet;
            }

            if (i >= has_acted.size() || !has_acted[i]) {
                // An all-in player (no chips left) cannot respond to a bet,
                // so they need not have acted this round for it to be complete.
                const Player* acting_player = (i < players.size()) ? players[i] : nullptr;
                const bool is_all_in = (acting_player != nullptr && acting_player->stack == 0);
                if (!is_all_in) {
                    return false;
                }
            }
        }

        if (target_bet < 0) {
            return false;
        }

        for (size_t i = 0; i < players.size(); ++i) {
            if (i >= folded.size() || folded[i]) {
                continue;
            }
            if (i >= player_bets.size()) {
                return false;
            }

            const int bet = player_bets[i];
            if (bet == target_bet) {
                continue;
            }

            // A short all-in (no chips left) is allowed to be below the
            // target bet; anyone else still owes a response.
            const Player* player = players[i];
            const bool is_all_in = (player != nullptr && player->stack == 0);
            if (!is_all_in) {
                return false;
            }
        }

        return true;
    }

    [[nodiscard]] Player* getCurrentPlayer() const {
        return current_player_to_act;
    }

    // Advance to next betting round
    bool advanceRound() {
        const BettingRound previous = current_betting_round;
        bool advanced = true;
        switch (current_betting_round) {
            case BettingRound::PREFLOP:
                current_betting_round = BettingRound::FLOP;
                break;
            case BettingRound::FLOP:
                current_betting_round = BettingRound::TURN;
                break;
            case BettingRound::TURN:
                current_betting_round = BettingRound::RIVER;
                break;
            case BettingRound::RIVER:
                current_betting_round = BettingRound::SHOWDOWN;
                break;
            default:
                advanced = false;
                break;
        }
        if (advanced) {
            last_advanced_round = previous;
        }
        return advanced;
    }
};

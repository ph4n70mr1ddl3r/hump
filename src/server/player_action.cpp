#include "player_action.hpp"
#include "../core/models/player.hpp"
#include "../core/hand.hpp"
#include "../common/constants.hpp"
#include "../common/time.hpp"
#include <algorithm>
#include <chrono>

namespace player_action {

bool validateAction(const Hand& hand, const Player& player, const std::string& action, int amount) {
    if (!canAct(hand, player)) {
        return false;
    }

    if (action != "fold" && action != "call" && action != "raise") {
        return false;
    }
    if (amount < 0) {
        return false;
    }

    // Fold action must have amount of 0
    if (action == "fold" && amount != 0) {
        return false;
    }

    // Validate player stack invariants
    if (player.stack < 0) {
        return false;
    }

    // Check player has enough stack for call/raise
    if (action == "call" || action == "raise") {
        if (amount > player.stack) {
            return false;
        }
    }

    // Validate call amount is correct (must match difference to highest bet)
    if (action == "call") {
        // Find the highest bet among all players (excluding current player)
        int max_bet = 0;
        for (size_t i = 0; i < hand.player_bets.size() && i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.players[i] == &player) {
                continue; // skip current player
            }
            if (hand.player_bets[i] > max_bet) {
                max_bet = hand.player_bets[i];
            }
        }
        
        // Get current player's current bet
        int player_current_bet = 0;
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.players[i] == &player && i < hand.player_bets.size()) {
                player_current_bet = hand.player_bets[i];
                break;
            }
        }
        
        int required_call = max_bet - player_current_bet;
        
        // Allow exact call amount when facing a bet, or check (0) when player
        // already has the highest bet (required_call <= 0).
        // Bug fix: previously required required_call == 0 to allow check,
        // but player should be able to check when they've already contributed
        // more than opponents.
        if (required_call > 0) {
            // Player is facing a bet: must call the exact amount, or call all-in for less.
            if (amount != required_call) {
                bool is_all_in_short_call = (amount == player.stack && player.stack < required_call);
                if (!is_all_in_short_call) {
                    return false;
                }
            }
        } else {
            // Player already has highest bet or more: check (0) is valid,
            // but any positive amount on "call" is invalid (would be a raise)
            if (amount != 0) {
                return false;
            }
        }
    }

    // Raise must be at least min raise (total bet must be at least min_raise),
    // except a short all-in raise is allowed when the player cannot reach min_raise.
    if (action == "raise") {
        // A player who has already acted at the current bet level may only
        // call or fold unless a full raise reopened the action. A short
        // all-in raise does not reopen betting, so the other players'
        // has_acted flags stay set.
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.players[i] == &player &&
                i < hand.has_acted.size() && hand.has_acted[i]) {
                return false;
            }
        }

        // Find current player's current bet
        int player_current_bet = 0;
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.players[i] == &player && i < hand.player_bets.size()) {
                player_current_bet = hand.player_bets[i];
                break;
            }
        }

        // Find the current maximum bet among all players.
        int current_max_bet = 0;
        for (size_t i = 0; i < hand.player_bets.size() && i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.player_bets[i] > current_max_bet) {
                current_max_bet = hand.player_bets[i];
            }
        }

        // A raise must actually increase the bet beyond the current maximum.
        // A zero or non-increasing amount is not a raise (it would be a check/call).
        int total_bet_after_raise = player_current_bet + amount;
        if (total_bet_after_raise <= current_max_bet) {
            return false;
        }

        // The total bet after raising must be at least min_raise
        if (total_bet_after_raise < hand.min_raise) {
            bool is_all_in_short_raise = (amount == player.stack);
            if (!is_all_in_short_raise) {
                return false;
            }
        }
    }

    // Player must be current player to act
    if (hand.current_player_to_act != &player) {
        return false;
    }
    return true;
}

bool applyAction(Hand& hand, Player& player, const std::string& action, int amount) {
    if (!validateAction(hand, player, action, amount)) {
        return false;
    }

    bool is_all_in_short_raise = false;

    if (action == "fold") {
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.players[i] == &player) {
                if (hand.folded.size() <= i) hand.folded.resize(i + 1, false);
                hand.folded[i] = true;
                break;
            }
        }
        // If folding leaves only one active player, hand is complete
        int active_players = 0;
        for (size_t i = 0; i < hand.folded.size(); ++i) {
            if (!hand.folded[i]) active_players++;
        }
        if (active_players <= 1) {
            hand.current_player_to_act = nullptr;
            hand.last_advanced_round = BettingRound::SHOWDOWN;
        }
    } else if (action == "call") {
        player.stack -= amount;
        hand.pot += amount;
    } else if (action == "raise") {
        int current_max_bet = 0;
        for (size_t i = 0; i < hand.player_bets.size() && i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.player_bets[i] > current_max_bet) {
                current_max_bet = hand.player_bets[i];
            }
        }
        int player_current_bet = 0;
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] == &player && i < hand.player_bets.size()) {
                player_current_bet = hand.player_bets[i];
                break;
            }
        }
        int new_total_bet = player_current_bet + amount;

        // A raise must actually increase the bet beyond the current maximum.
        if (new_total_bet <= current_max_bet) {
            return false;
        }

        int raise_size = new_total_bet - current_max_bet;
        is_all_in_short_raise = (amount == player.stack && new_total_bet < hand.min_raise);

        player.stack -= amount;
        hand.pot += amount;
        // A short all-in raise does not establish a new minimum raise.
        if (!is_all_in_short_raise && raise_size > 0) {
            hand.min_raise = new_total_bet + raise_size;
        }
    }

    // Update player's total bet amount
    if (action != "fold") {
        // Find player index
        size_t player_index = hand.players.size();
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.players[i] == &player) {
                player_index = i;
                break;
            }
        }
        if (player_index < hand.players.size()) {
            // Ensure player_bets vector is large enough
            if (hand.player_bets.size() <= player_index) {
                hand.player_bets.resize(player_index + 1, 0);
            }
            hand.player_bets[player_index] += amount;
        }
    }

    // Track that this player has acted at the current bet level. A full
    // raise reopens the betting for every other player still in the hand;
    // a short all-in raise does not.
    if (hand.has_acted.size() < hand.players.size()) {
        hand.has_acted.resize(hand.players.size(), false);
    }
    for (size_t i = 0; i < hand.players.size(); ++i) {
        if (hand.players[i] == &player) {
            hand.has_acted[i] = true;
            if (action == "raise" && !is_all_in_short_raise) {
                for (size_t j = 0; j < hand.has_acted.size(); ++j) {
                    if (j != i) hand.has_acted[j] = false;
                }
            }
            break;
        }
    }

    // Record action history
    ActionHistory history_entry;
    history_entry.player = &player;
    history_entry.action = action;
    history_entry.amount = amount;
    history_entry.timestamp = common::nowMs();
    hand.history.push_back(history_entry);

    // Capture round completion before turn advancement resets per-round state.
    const bool betting_round_completed = hand.isBettingRoundComplete();

    // Advance current player (simplified - heads-up only, doesn't account for folded players or round transitions)
    // In a full NLHE implementation, this would:
    // 1. Skip folded players
    // 2. Check if betting round is complete
    // 3. Handle big blind preflop special case
    // 4. Rotate to next active player considering all betting rules
    if (hand.players.size() == 2) {
        // Check if current betting round is complete
        if (betting_round_completed && hand.current_betting_round != BettingRound::SHOWDOWN) {
            if (poker::isHandComplete(hand)) {
                hand.last_advanced_round = BettingRound::SHOWDOWN;
                hand.current_player_to_act = nullptr;
            } else {
                BettingRound previous_round = hand.current_betting_round;
                if (hand.current_betting_round == BettingRound::PREFLOP) {
                    hand.current_betting_round = BettingRound::FLOP;
                    for (int i = 0; i < 3; ++i) {
                        if (!hand.deck.empty()) {
                            hand.community_cards.push_back(hand.deck.deal());
                        }
                    }
                } else if (hand.current_betting_round == BettingRound::FLOP) {
                    hand.current_betting_round = BettingRound::TURN;
                    if (!hand.deck.empty()) {
                        hand.community_cards.push_back(hand.deck.deal());
                    }
                } else if (hand.current_betting_round == BettingRound::TURN) {
                    hand.current_betting_round = BettingRound::RIVER;
                    if (!hand.deck.empty()) {
                        hand.community_cards.push_back(hand.deck.deal());
                    }
                } else if (hand.current_betting_round == BettingRound::RIVER) {
                    hand.current_betting_round = BettingRound::SHOWDOWN;
                }
                hand.last_advanced_round = previous_round;
                // Return any uncalled excess before the bets are reset
                // below. A round can only complete with unequal bets when
                // the lower bettor is all-in for less, so the amount the
                // highest bettor put in above the next-highest bet was
                // never called and can no longer be won by anyone.
                // Resetting player_bets without this would erase the
                // excess from the record and award it to the hand winner
                // when the pot is later distributed.
                {
                    int highest_bet = 0;
                    int matched_bet = 0;
                    for (size_t i = 0; i < hand.players.size(); ++i) {
                        if (!hand.players[i] || i >= hand.player_bets.size()) continue;
                        if (i < hand.folded.size() && hand.folded[i]) continue;
                        int bet = hand.player_bets[i];
                        if (bet > highest_bet) {
                            matched_bet = highest_bet;
                            highest_bet = bet;
                        } else if (bet > matched_bet) {
                            // Includes bet == highest_bet: a bet matched
                            // by another player is fully matched, so the
                            // second-highest value must count duplicates.
                            matched_bet = bet;
                        }
                    }
                    for (size_t i = 0; i < hand.players.size(); ++i) {
                        if (!hand.players[i] || i >= hand.player_bets.size()) continue;
                        if (i < hand.folded.size() && hand.folded[i]) continue;
                        int excess = hand.player_bets[i] - matched_bet;
                        if (excess <= 0) continue;
                        if (excess > hand.pot) excess = hand.pot;
                        hand.players[i]->stack += excess;
                        hand.pot -= excess;
                        hand.player_bets[i] -= excess;
                    }
                }
                for (size_t i = 0; i < hand.player_bets.size(); ++i) {
                    hand.player_bets[i] = 0;
                }
                std::fill(hand.has_acted.begin(), hand.has_acted.end(), false);
                hand.min_raise = common::constants::BIG_BLIND;
                if (hand.current_betting_round == BettingRound::SHOWDOWN) {
                    hand.current_player_to_act = nullptr;
                } else if (!hand.players.empty()) {
                    // Heads-up postflop action starts with the big blind (the player
                    // who is not the button/small blind). Preflop order is handled
                    // when the hand is created.
                    size_t big_blind_idx = 1;
                    if (hand.table) {
                        // After blind index swap: dealer=0 → BB at players[1]; dealer=1 → BB at players[0]
                        big_blind_idx = (hand.table->dealer_button_position == 0) ? 1 : 0;
                    }
                    if (big_blind_idx < hand.players.size()) {
                        hand.current_player_to_act = hand.players[big_blind_idx];
                    } else {
                        hand.current_player_to_act = hand.players[0];
                    }
                }
            }
        } else {
            // Check if hand is complete (only one active player remains)
            int active_players = 0;
            for (size_t i = 0; i < hand.folded.size(); ++i) {
                if (!hand.folded[i]) active_players++;
            }
            if (active_players <= 1) {
                hand.last_advanced_round = BettingRound::SHOWDOWN;
                hand.current_player_to_act = nullptr;
            } else {
                hand.current_player_to_act = (hand.current_player_to_act == hand.players[0]) ? hand.players[1] : hand.players[0];
            }
        }
    }

    // If the betting round is complete and no more betting is possible, run
    // out the board: when at most one active player still has chips, no
    // player can raise and no one can be asked to act. In heads-up this
    // covers one player all-in against an opponent with chips as well as both
    // players all-in; advancing through the remaining rounds deals the board
    // and reaches showdown. Requiring the round to be complete first is
    // essential: an all-in raise is complete only after the opponent responds.
    if (betting_round_completed && hand.current_betting_round != BettingRound::SHOWDOWN) {
        int active_players = 0;
        int active_with_chips = 0;
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (i < hand.folded.size() && hand.folded[i]) continue;
            if (!hand.players[i]) continue;
            ++active_players;
            if (hand.players[i]->stack > 0) {
                ++active_with_chips;
            }
        }
        if (active_players >= 2 && active_with_chips <= 1) {
            while (hand.current_betting_round != BettingRound::SHOWDOWN) {
                const bool advanced = hand.advanceRound();
                if (!advanced) break;
                switch (hand.current_betting_round) {
                    case BettingRound::FLOP:
                        for (int i = 0; i < 3; ++i) {
                            if (!hand.deck.empty()) {
                                hand.community_cards.push_back(hand.deck.deal());
                            }
                        }
                        break;
                    case BettingRound::TURN:
                    case BettingRound::RIVER:
                        if (!hand.deck.empty()) {
                            hand.community_cards.push_back(hand.deck.deal());
                        }
                        break;
                    default:
                        break;
                }
            }
            hand.last_advanced_round = BettingRound::SHOWDOWN;
            hand.current_player_to_act = nullptr;
        }
    }

    return true;
}

bool canAct(const Hand& hand, const Player& player) {
    if (player.connection_status != ConnectionStatus::CONNECTED) {
        return false;
    }
    if (player.is_sitting_out) {
        return false;
    }
    for (size_t i = 0; i < hand.players.size(); ++i) {
        if (hand.players[i] && hand.players[i] == &player) {
            if (i < hand.folded.size() && hand.folded[i]) {
                return false;
            }
            return true;
        }
    }
    return false;
}

ActionRequestOptions computeActionOptions(const Hand& hand, const Player& player) {
    ActionRequestOptions opts;

    int max_bet = 0;
    int player_bet = 0;
    bool player_has_acted = false;
    for (size_t i = 0; i < hand.players.size(); ++i) {
        if (i >= hand.player_bets.size()) {
            break;
        }
        if (hand.player_bets[i] > max_bet) {
            max_bet = hand.player_bets[i];
        }
        if (hand.players[i] && hand.players[i] == &player) {
            player_bet = hand.player_bets[i];
            if (i < hand.has_acted.size() && hand.has_acted[i]) {
                player_has_acted = true;
            }
        }
    }

    const int required_call = std::max(0, max_bet - player_bet);
    const int stack = std::max(0, player.stack);
    // A short-stacked player's call is all-in for less than the amount
    // owed. Advertise (and let the client send) the chips they would
    // actually put in; advertising the full amount owed would exceed
    // their stack and be rejected by validateAction.
    opts.call_amount = std::min(required_call, stack);
    // Raise amounts are additional chips on top of the player's current
    // bet, so an all-in raise puts in the player's whole remaining stack.
    opts.min_raise = std::max(0, hand.min_raise - player_bet);
    opts.max_raise = stack;

    int active_players = 0;
    for (size_t i = 0; i < hand.players.size(); ++i) {
        if (hand.players[i] && (i >= hand.folded.size() || !hand.folded[i])) {
            active_players++;
        }
    }
    if (active_players > 1) {
        opts.possible_actions.push_back("fold");
    }

    // Call (including a check for 0, and a short all-in call for the
    // player's whole stack) is available whenever the player has chips.
    if (stack > 0) {
        opts.possible_actions.push_back("call");
    }

    // A raise is available whenever putting in the player's whole stack
    // would take their total bet above the current maximum, unless the
    // player has already acted at this bet level without a full raise
    // reopening the action (a short all-in raise does not reopen it).
    // Covering the full minimum raise is not required: validateAction
    // accepts a short all-in raise below min_raise, so gating on
    // max_raise >= min_raise hid that legal raise from short-stacked
    // players entirely. In that case the whole stack is the only legal
    // raise amount, so cap the advertised min_raise at the stack to keep
    // the advertised [min_raise, max_raise] range non-empty and acceptable.
    const bool can_raise =
        stack > 0 && player_bet + stack > max_bet && !player_has_acted;
    if (can_raise) {
        // When the player's stack is too small to reach hand.min_raise
        // (opts.min_raise > opts.max_raise), the only legal raise is a
        // short all-in for the whole stack (amount == stack), which
        // validateAction accepts. Cap min_raise at max_raise so the
        // advertised [min_raise, max_raise] range contains at least the
        // single valid value (max_raise). For a player with enough stack,
        // min_raise <= max_raise and the full advertised range is kept.
        if (opts.min_raise > opts.max_raise) {
            opts.min_raise = opts.max_raise;
        }
        opts.possible_actions.push_back("raise");
    }

    return opts;
}

int getMinRaise(const Hand& hand) {
    return hand.min_raise;
}

int getMaxRaise(const Hand& hand, const Player& player) {
    (void)hand;
    return player.stack;
}

} // namespace player_action
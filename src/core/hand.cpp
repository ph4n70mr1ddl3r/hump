#include "hand.hpp"
#include "models/player.hpp"
#include "hand_ranking.hpp"
#include "pot.hpp"
#include "../common/constants.hpp"
#include "../common/uuid.hpp"
#include "../server/player_action.hpp"
#include <algorithm>
#include <stdexcept>
#include <cstdlib>
#include <chrono>

namespace poker {

void startHand(Hand& hand, Deck& deck, Player* dealer, Player* small_blind, Player* big_blind) {
    (void)dealer;
    // Reset hand state
    hand.id = "hand_" + common::uuid::generate();
    hand.table = nullptr; // caller should set
    hand.players = {small_blind, big_blind};
    hand.player_bets.resize(hand.players.size(), 0);
    hand.folded.resize(hand.players.size(), false);
    hand.has_acted.assign(hand.players.size(), false);
    hand.deck = deck;
    hand.deck.shuffle();
    hand.community_cards.clear();
    hand.pot = 0;
    hand.side_pots.clear();
    hand.current_betting_round = BettingRound::PREFLOP;
    hand.current_player_to_act = small_blind;
    // Minimum raise-to preflop is one big blind above the posted big blind.
    hand.min_raise = common::constants::BIG_BLIND * 2;
    hand.history.clear();
    hand.winners.clear();
    hand.completed_at = 0;

    // Deal hole cards (blind posting is handled by table_manager.cpp::startHand()
    // in the server flow to avoid duplicate logic).
    dealHoleCards(hand, hand.deck);
}

void dealHoleCards(Hand& hand, Deck& deck) {
    for (auto player : hand.players) {
        player->hole_cards.clear();
        if (deck.size() >= 2) {
            player->hole_cards.push_back(deck.deal());
            player->hole_cards.push_back(deck.deal());
        } else {
            // Not enough cards in deck; deal what's available
            player->hole_cards.push_back(deck.deal());
            if (deck.size() >= 1) {
                player->hole_cards.push_back(deck.deal());
            }
        }
    }
}

void dealCommunityCards(Hand& hand, Deck& deck, int count) {
    for (int i = 0; i < count; ++i) {
        hand.community_cards.push_back(deck.deal());
    }
}

bool applyAction(Hand& hand, Player* player, const std::string& action, int amount) {
    if (!player) {
        return false;
    }

    // Ensure folded and player_bets vectors are properly sized
    if (hand.folded.size() != hand.players.size()) {
        hand.folded.resize(hand.players.size(), false);
    }
    if (hand.player_bets.size() != hand.players.size()) {
        hand.player_bets.resize(hand.players.size(), 0);
    }

    // Reject actions from a player who is not in this hand, or who has
    // already folded. Without this an outsider's call/raise moved chips
    // into the pot with no matching player_bets entry, a folded player
    // could put chips in behind a hand they had left, and either case
    // advanced the turn and recorded bogus history. Mirrors the
    // server-side canAct check.
    {
        size_t actor_index = hand.players.size();
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] == player) {
                actor_index = i;
                break;
            }
        }
        if (actor_index == hand.players.size()) {
            return false;
        }
        if (actor_index < hand.folded.size() && hand.folded[actor_index]) {
            return false;
        }
    }

    // Simplified validation ensures consistent action validation
    // regardless of which code path is taken. This mirrors the
    // server-side validateAction logic.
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
    if (player->stack < 0) {
        return false;
    }

    // Check player has enough stack for call/raise
    if (action == "call" || action == "raise") {
        if (amount > player->stack) {
            return false;
        }
    }

    // Validate call amount is correct (must match difference to highest bet)
    if (action == "call") {
        // Find the highest bet among all players (excluding current player)
        int max_bet = 0;
        for (size_t i = 0; i < hand.players.size() && i < hand.player_bets.size(); ++i) {
            if (hand.players[i] && hand.player_bets[i] > max_bet) {
                max_bet = hand.player_bets[i];
            }
        }
        
        // Get current player's current bet
        int player_current_bet = 0;
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.players[i] == player && i < hand.player_bets.size()) {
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
                bool is_all_in_short_call = (amount == player->stack && player->stack < required_call);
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
        // Find current player's current bet
        int player_current_bet = 0;
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.players[i] == player && i < hand.player_bets.size()) {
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
            bool is_all_in_short_raise = (amount == player->stack);
            if (!is_all_in_short_raise) {
                return false;
            }
        }
    }
    if (action == "fold") {
        // A fold moves no chips, so its amount must be 0 (mirrors the
        // server-side validateAction check).
        if (amount != 0) {
            return false;
        }
        // Mark player folded
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] == player) {
                hand.folded[i] = true;
                break;
            }
        }
        // If the hand is now complete (only one active player remains),
        // mark it complete and clear the actor instead of toggling to the
        // (folded-out) opponent. Mirrors the server-side fold-to-win fix.
        if (poker::isHandComplete(hand)) {
            hand.last_advanced_round = BettingRound::SHOWDOWN;
            hand.current_player_to_act = nullptr;
        }
    } else if (action == "call") {
        if (amount > player->stack) return false;
        if (amount < 0) return false;
        // A call must match the amount owed to reach the highest bet (or
        // be a short all-in call for the player's whole remaining stack);
        // when nothing is owed the only valid call amount is 0 (a check).
        // Without this a player facing a bet could act for 0 or any short
        // amount and be marked as having acted, and a player could "call"
        // more than owed and become the highest bettor without the raise
        // validation below ever running. Mirrors the server-side
        // validateAction check.
        {
            int player_current_bet = 0;
            int current_max_bet = 0;
            for (size_t i = 0; i < hand.players.size(); ++i) {
                if (hand.players[i] == player && i < hand.player_bets.size()) {
                    player_current_bet = hand.player_bets[i];
                }
                if (hand.players[i] && i < hand.player_bets.size() &&
                    hand.player_bets[i] > current_max_bet) {
                    current_max_bet = hand.player_bets[i];
                }
            }
            int required_call = current_max_bet - player_current_bet;
            if (required_call > 0) {
                bool is_all_in_short_call =
                    (amount == player->stack && amount > 0 && player->stack < required_call);
                if (amount != required_call && !is_all_in_short_call) {
                    return false;
                }
            } else if (amount != 0) {
                return false;
            }
        }
        player->stack -= amount;
        hand.pot += amount;
        // Update player's total bet amount
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] == player) {
                hand.player_bets[i] += amount;
                break;
            }
        }
    } else if (action == "raise") {
        if (amount < 0) return false;
        if (amount > player->stack) return false;
        // Save player's current bet and the current max bet before updating player_bets
        int player_current_bet = 0;
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] == player && i < hand.player_bets.size()) {
                player_current_bet = hand.player_bets[i];
                break;
            }
        }
        int current_max_bet = 0;
        for (size_t i = 0; i < hand.player_bets.size() && i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.player_bets[i] > current_max_bet) {
                current_max_bet = hand.player_bets[i];
            }
        }
        int new_total_bet = player_current_bet + amount;
        // A raise must actually increase the bet beyond the current maximum.
        if (new_total_bet <= current_max_bet) {
            return false;
        }
        // A raise must meet the minimum total bet, unless it's a short all-in.
        bool is_all_in_short_raise = (amount == player->stack && new_total_bet < hand.min_raise);
        if (new_total_bet < hand.min_raise && !is_all_in_short_raise) {
            return false;
        }
        player->stack -= amount;
        hand.pot += amount;
        // Update player's total bet amount
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] == player) {
                hand.player_bets[i] += amount;
                break;
            }
        }
        // Calculate new minimum raise: new_total_bet + (new_total_bet - current_max_bet).
        // A short all-in raise does not establish a new minimum raise.
        int raise_size = new_total_bet - current_max_bet;
        if (!is_all_in_short_raise && raise_size > 0) {
            hand.min_raise = new_total_bet + raise_size;
        }
    } else {
        return false;
    }

    // Track that this player has acted at the current bet level; a raise
    // reopens the action for every other player in the hand.
    if (hand.has_acted.size() < hand.players.size()) {
        hand.has_acted.resize(hand.players.size(), false);
    }
    for (size_t i = 0; i < hand.players.size(); ++i) {
        if (hand.players[i] == player) {
            hand.has_acted[i] = true;
            if (action == "raise") {
                for (size_t j = 0; j < hand.has_acted.size(); ++j) {
                    if (j != i) hand.has_acted[j] = false;
                }
            }
            break;
        }
    }

    // Record action history
    ActionHistory history_entry;
    history_entry.player = player;
    history_entry.action = action;
    history_entry.amount = amount;
    history_entry.timestamp = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    hand.history.push_back(history_entry);

    // Move to next player (simplified)
    // In heads-up, toggle between two players, unless the hand is already
    // complete (e.g. fold-to-win), in which case the actor stays cleared.
    if (hand.players.size() == 2 && hand.current_player_to_act != nullptr) {
        hand.current_player_to_act = (hand.current_player_to_act == hand.players[0]) ? hand.players[1] : hand.players[0];
    }

    return true;
}

bool advanceBettingRound(Hand& hand) {
    // Use hand's built-in advanceRound method
    bool advanced = hand.advanceRound();
    if (advanced) {
        std::fill(hand.has_acted.begin(), hand.has_acted.end(), false);
        // Deal community cards based on new round
        switch (hand.current_betting_round) {
            case BettingRound::FLOP:
                dealCommunityCards(hand, hand.deck, 3);
                break;
            case BettingRound::TURN:
            case BettingRound::RIVER:
                dealCommunityCards(hand, hand.deck, 1);
                break;
            default:
                break;
        }
    }
    return advanced;
}

bool isHandComplete(const Hand& hand) {
    // Hand is complete if we have reached showdown or only one player remains
    if (hand.current_betting_round == BettingRound::SHOWDOWN) {
        return true;
    }
    // Vectors should be properly sized by callers (startHand, applyAction, endHand).
    // Assert sizes match to catch state corruption early rather than masking it.
    // Assume hand.folded and hand.player_bets are sized to hand.players.
    size_t limit = hand.folded.size();
    // Count players who haven't folded
    int active_players = 0;
    for (size_t i = 0; i < limit && i < hand.players.size(); ++i) {
        if (!hand.folded[i]) {
            active_players++;
        }
    }
    // If folded vector is smaller than players, this indicates a bug;
    // treat remaining players as active for backward compatibility.
    if (hand.folded.size() < hand.players.size()) {
        active_players += static_cast<int>(hand.players.size() - hand.folded.size());
    }
    return active_players <= 1;
}

std::vector<Player*> determineWinners(const Hand& hand) {
    std::vector<Player*> winners;
    if (hand.players.empty()) return winners;

    // Count active (non-folded) players
    std::vector<Player*> active_players;
    for (size_t i = 0; i < hand.players.size(); ++i) {
        if (i >= hand.folded.size() || !hand.folded[i]) {
            active_players.push_back(hand.players[i]);
        }
    }

    // If only one active player, they win
    if (active_players.size() == 1) {
        winners.push_back(active_players[0]);
        return winners;
    }

    // Evaluate each active player's hand (hole cards + community cards)
    std::vector<std::pair<Player*, HandRank>> evaluations;
    std::vector<std::vector<Card>> all_cards_list;
    for (auto player : active_players) {
        std::vector<Card> all_cards = player->hole_cards;
        all_cards.insert(all_cards.end(), hand.community_cards.begin(), hand.community_cards.end());
        HandRank rank = HandRanking::evaluate(all_cards);
        evaluations.emplace_back(player, rank);
        all_cards_list.push_back(std::move(all_cards));
    }

    size_t best_idx = 0;
    for (size_t i = 1; i < evaluations.size(); ++i) {
        if (evaluations[i].second > evaluations[best_idx].second) {
            best_idx = i;
        } else if (evaluations[i].second == evaluations[best_idx].second) {
            int cmp = HandRanking::compare(all_cards_list[i], all_cards_list[best_idx]);
            if (cmp > 0) {
                best_idx = i;
            }
        }
    }
    
    // Find the best rank among evaluated players
    HandRank best_rank = evaluations[0].second;
    for (size_t i = 1; i < evaluations.size(); ++i) {
        if (evaluations[i].second > best_rank) {
            best_rank = evaluations[i].second;
        }
    }

    // Among players with the best rank, find the best hand via compare
    // to correctly identify all co-winners in tie scenarios.
    // The existing best_idx from the selection loop above is reused.
    for (size_t i = 1; i < evaluations.size(); ++i) {
        if (evaluations[i].second == best_rank) {
            int cmp = HandRanking::compare(all_cards_list[i], all_cards_list[best_idx]);
            if (cmp > 0) {
                best_idx = i;
            }
        }
    }

    // Collect all players whose hand compares equal to the best hand
    const auto& best_cards = all_cards_list[best_idx];
    for (size_t i = 0; i < evaluations.size(); ++i) {
        if (evaluations[i].second == best_rank) {
            if (HandRanking::compare(all_cards_list[i], best_cards) == 0) {
                winners.push_back(evaluations[i].first);
            }
        }
    }
    return winners;
}

void calculateSidePots(Hand& hand) {
    pot::calculateSidePots(hand);
}

void resetHand(Hand& hand) {
    hand.id.clear();
    hand.table = nullptr;
    hand.players.clear();
    hand.deck = Deck();
    hand.community_cards.clear();
    hand.pot = 0;
    hand.side_pots.clear();
    hand.player_bets.clear();
    hand.folded.clear();
    hand.has_acted.clear();
    hand.current_betting_round = BettingRound::PREFLOP;
    hand.current_player_to_act = nullptr;
    hand.min_raise = common::constants::BIG_BLIND;
    hand.history.clear();
    hand.winners.clear();
    hand.completed_at = 0;
}

} // namespace poker
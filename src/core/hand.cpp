#include "hand.hpp"
#include "models/player.hpp"
#include "hand_ranking.hpp"
#include "pot.hpp"
#include "../common/constants.hpp"
#include "../common/time.hpp"
#include "../common/uuid.hpp"
#include <algorithm>
#include <stdexcept>
#include <cstdlib>
#include <chrono>

namespace poker {

void startHand(Hand& hand, Deck& deck, Player* dealer, Player* small_blind, Player* big_blind) {
    (void)dealer;
    if (!small_blind || !big_blind) {
        throw std::invalid_argument("startHand: small_blind and big_blind must not be null");
    }
    // Reset hand state
    hand.id = "hand_" + common::uuid::generate();
    hand.table = nullptr; // caller should set
    hand.players = {small_blind, big_blind};
    hand.player_bets.assign(hand.players.size(), 0);
    hand.folded.assign(hand.players.size(), false);
    hand.has_acted.assign(hand.players.size(), false);
    hand.deck = deck;
    hand.deck.shuffle();
    hand.community_cards.clear();
    hand.pot = 0;
    hand.side_pots.clear();
    hand.current_betting_round = BettingRound::PREFLOP;
    hand.last_advanced_round = BettingRound::SHOWDOWN;
    hand.current_player_to_act = small_blind;
    // Minimum raise-to preflop is one big blind above the posted big blind.
    hand.min_raise = common::constants::BIG_BLIND * 2;
    hand.history.clear();
    hand.winners.clear();
    hand.completed_at = 0;

    // Post blinds: each player posts min(stack, blind amount). A player whose
    // stack covers the blind fully posts only the blind; otherwise posts all
    // remaining chips (an all-in blind). Updates pot, player_bets, and stacks.
    int sb_amount = std::min(small_blind->stack, common::constants::SMALL_BLIND);
    if (sb_amount > 0) {
        small_blind->stack -= sb_amount;
        hand.pot += sb_amount;
        hand.player_bets[0] += sb_amount;
    }
    int bb_amount = std::min(big_blind->stack, common::constants::BIG_BLIND);
    if (bb_amount > 0) {
        big_blind->stack -= bb_amount;
        hand.pot += bb_amount;
        hand.player_bets[1] += bb_amount;
    }

    // Deal hole cards.
    dealHoleCards(hand, hand.deck);
}

void dealHoleCards(Hand& hand, Deck& deck) {
    for (auto player : hand.players) {
        if (!player) {
            throw std::invalid_argument("dealHoleCards: null player");
        }
        if (deck.size() < 2) {
            throw std::out_of_range("dealHoleCards: insufficient cards in deck");
        }
        player->hole_cards.clear();
        player->hole_cards.push_back(deck.deal());
        player->hole_cards.push_back(deck.deal());
    }
}

void dealCommunityCards(Hand& hand, Deck& deck, int count) {
    if (count < 0) {
        throw std::invalid_argument("dealCommunityCards: count cannot be negative");
    }
    if (deck.size() < static_cast<std::size_t>(count)) {
        throw std::out_of_range("dealCommunityCards: insufficient cards in deck");
    }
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

    // Note: validation is intentionally self-contained here (not delegated
    // to player_action::validateAction) because core must not depend on the
    // server module: tests link core alone, and server depends on core.
    // The checks below mirror player_action::validateAction's amount rules
    // for call/raise/fold so both paths stay consistent; keep them in sync
    // when changing those rules. The server additionally enforces connection
    // status, sitting-out state, turn order, and the short-all-in reopening
    // rule. A short all-in raise (all-in for less than min_raise) does not
    // reopen the action for players who have already acted at this bet level.
    bool is_all_in_short_raise = false;

    // Raise must be at least min raise (total bet must be at least min_raise),
    // except a short all-in raise is allowed when the player cannot reach min_raise.
    if (action == "raise") {
        // A player who has already acted at the current bet level may only
        // call or fold unless a full raise reopened the action. This mirrors
        // server-side validateAction.
        for (size_t i = 0; i < hand.players.size(); ++i) {
            if (hand.players[i] && hand.players[i] == player &&
                i < hand.has_acted.size() && hand.has_acted[i]) {
                return false;
            }
        }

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
            if (amount != player->stack) {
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
        is_all_in_short_raise = (amount == player->stack && new_total_bet < hand.min_raise);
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

    // Track that this player has acted at the current bet level; a full
    // raise reopens the action for every other player in the hand, while a
    // short all-in raise does not (mirrors player_action::applyAction).
    if (hand.has_acted.size() < hand.players.size()) {
        hand.has_acted.resize(hand.players.size(), false);
    }
    for (size_t i = 0; i < hand.players.size(); ++i) {
        if (hand.players[i] == player) {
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
    history_entry.player = player;
    history_entry.action = action;
    history_entry.amount = amount;
    history_entry.timestamp = common::nowMs();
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
        // A new street resets the minimum raise-to to one big blind (the
        // minimum opening bet), exactly like the server-side round advance:
        // without this, a preflop raise's minimum (e.g. 36 after a raise to
        // 20) would wrongly carry into the flop and price out the minimum
        // bet/raise the data-model spec requires ("resets to BB on each
        // postflop street").
        hand.min_raise = common::constants::BIG_BLIND;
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
    // Count players who haven't folded. If the folded vector is shorter
    // than players (callers that haven't resized it), treat the
    // missing entries as active to stay backward compatible.
    int active_players = 0;
    for (size_t i = 0; i < hand.players.size(); ++i) {
        bool folded = (i < hand.folded.size()) && hand.folded[i];
        if (!folded) {
            active_players++;
        }
    }
    return active_players <= 1;
}

std::vector<Player*> determineWinners(const Hand& hand) {
    std::vector<Player*> active_players;
    for (size_t i = 0; i < hand.players.size(); ++i) {
        if (!hand.players[i]) continue;
        if (i < hand.folded.size() && hand.folded[i]) continue;
        active_players.push_back(hand.players[i]);
    }
    return determineWinnersAmong(hand, active_players);
}

std::vector<Player*> determineWinnersAmong(const Hand& hand, const std::vector<Player*>& candidates) {
    std::vector<Player*> winners;
    std::vector<Player*> players;
    for (Player* candidate : candidates) {
        if (candidate) players.push_back(candidate);
    }
    if (players.empty()) return winners;

    // If only one candidate remains, they win
    if (players.size() == 1) {
        winners.push_back(players[0]);
        return winners;
    }

    // Evaluate each candidate's hand (hole cards + community cards)
    // Guard against <5 cards (e.g. hand ending prematurely before river) to
    // avoid throwing std::invalid_argument, per review Finding 5.
    std::vector<std::pair<Player*, HandRank>> evaluations;
    std::vector<std::vector<Card>> all_cards_list;
    for (auto player : players) {
        std::vector<Card> all_cards = player->hole_cards;
        all_cards.insert(all_cards.end(), hand.community_cards.begin(), hand.community_cards.end());
        HandRank rank;
        if (all_cards.size() < 5 || all_cards.size() > 7) {
            rank = HandRank::HIGH_CARD; // treat as high card when card count is not 5-7
        } else {
            rank = HandRanking::evaluate(all_cards);
        }
        evaluations.emplace_back(player, rank);
        all_cards_list.push_back(std::move(all_cards));
    }

    // Find the best rank among all evaluated players
    HandRank best_rank = evaluations[0].second;
    for (size_t i = 1; i < evaluations.size(); ++i) {
        if (evaluations[i].second > best_rank) {
            best_rank = evaluations[i].second;
        }
    }

    // Collect all indices of players with the best rank
    std::vector<size_t> best_rank_indices;
    for (size_t i = 0; i < evaluations.size(); ++i) {
        if (evaluations[i].second == best_rank) {
            best_rank_indices.push_back(i);
        }
    }

    // Use the first best-rank player's cards as reference for comparison
    size_t reference_idx = best_rank_indices[0];

    // Collect all players whose hand compares equal to the best hand
    const auto& best_cards = all_cards_list[reference_idx];
    for (size_t i = 0; i < evaluations.size(); ++i) {
        if (evaluations[i].second == best_rank) {
            bool hands_equal = false;
            if (all_cards_list[i].size() < 5 || all_cards_list[i].size() > 7 ||
                best_cards.size() < 5 || best_cards.size() > 7) {
                // Not enough cards for comparison; treat as equal
                hands_equal = true;
            } else {
                hands_equal = (HandRanking::compare(all_cards_list[i], best_cards) == 0);
            }
            if (hands_equal) {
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
    hand.last_advanced_round = BettingRound::SHOWDOWN;
    hand.current_player_to_act = nullptr;
    hand.min_raise = common::constants::BIG_BLIND * 2;
    hand.history.clear();
    hand.winners.clear();
    hand.completed_at = 0;
}

} // namespace poker
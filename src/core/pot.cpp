#include "pot.hpp"
#include "models/player.hpp"
#include "models/table.hpp"
#include "models/hand.hpp"
#include "hand_ranking.hpp"
#include "../common/logging.hpp"
#include <algorithm>
#include <limits>
#include <vector>

namespace pot {

std::vector<SidePot> calculateSidePots(const std::vector<Player*>& players, const std::vector<int>& bets) {
    if (players.size() != bets.size()) {
        common::log::log(common::log::Level::ERROR, "calculateSidePots: players/bets size mismatch");
        return {};
    }
    std::vector<SidePot> side_pots;

    if (players.empty()) {
        return side_pots;
    }

    // Create vector of indices to sort by bet amount
    std::vector<size_t> indices(players.size());
    for (size_t i = 0; i < players.size(); ++i) {
        indices[i] = i;
    }

    // Sort indices by bet amount ascending
    std::sort(indices.begin(), indices.end(),
        [&bets](size_t a, size_t b) { return bets[a] < bets[b]; });

    // Calculate side pots
    int previous_bet = 0;
    for (size_t i = 0; i < indices.size(); ++i) {
        int current_bet = bets[indices[i]];
        if (current_bet == previous_bet) {
            continue;
        }

        // Players from i to end are eligible for this side pot
        SidePot pot;
        pot.amount = (current_bet - previous_bet) * (indices.size() - i);

        // Add eligible players
        for (size_t j = i; j < indices.size(); ++j) {
            pot.eligible_players.push_back(players[indices[j]]);
        }

        side_pots.push_back(pot);
        previous_bet = current_bet;
    }

    return side_pots;
}

void calculateSidePots(Hand& hand) {
    hand.side_pots.clear();

    int matched_bet = std::numeric_limits<int>::max();
    for (size_t i = 0; i < hand.players.size(); ++i) {
        if (i < hand.folded.size() && hand.folded[i]) continue;
        int bet = (i < hand.player_bets.size()) ? hand.player_bets[i] : 0;
        matched_bet = std::min(matched_bet, bet);
    }
    if (matched_bet == std::numeric_limits<int>::max()) {
        matched_bet = 0;
    }

    int uncalled = 0;
    for (size_t idx = 0; idx < hand.players.size(); ++idx) {
        Player* player = hand.players[idx];
        if (!player) continue;
        if (idx < hand.folded.size() && hand.folded[idx]) continue;
        int bet = (idx < hand.player_bets.size()) ? hand.player_bets[idx] : 0;
        if (bet <= matched_bet) continue;

        int excess = bet - matched_bet;
        uncalled += excess;
        SidePot side_pot;
        side_pot.amount = excess;

        // FIX: Add all players with bet > matched_bet as eligible for this side pot,
        // not just the triggering player. This ensures correct side pot eligibility
        // in multi-player all-in situations while maintaining chip conservation.
        for (size_t j = 0; j < hand.players.size(); ++j) {
            if (!hand.players[j]) continue;
            if (idx < hand.folded.size() && hand.folded[idx]) continue;
            if (j < hand.folded.size() && hand.folded[j]) continue;
            int other_bet = (j < hand.player_bets.size()) ? hand.player_bets[j] : 0;
            if (other_bet > matched_bet) {
                side_pot.eligible_players.push_back(hand.players[j]);
            }
        }

        hand.side_pots.push_back(side_pot);
    }

    hand.pot = std::max(0, hand.pot - uncalled);
}

std::vector<Player*> getEligiblePlayersForPot(const std::vector<Player*>& players, const std::vector<int>& bets, int pot_threshold) {
    if (players.size() != bets.size()) {
        common::log::log(common::log::Level::ERROR, "getEligiblePlayersForPot: players/bets size mismatch");
        return {};
    }
    std::vector<Player*> eligible;

    for (size_t i = 0; i < players.size(); ++i) {
        if (bets[i] >= pot_threshold) {
            eligible.push_back(players[i]);
        }
    }

    return eligible;
}

void distributePot(Hand& hand, const std::vector<Player*>& winners) {
    if (!winners.empty() && hand.pot > 0) {
        int share = hand.pot / static_cast<int>(winners.size());
        int remainder = hand.pot % static_cast<int>(winners.size());
        for (size_t i = 0; i < winners.size(); ++i) {
            if (!winners[i]) continue;
            int amount = share + (i < static_cast<size_t>(remainder) ? 1 : 0);
            if (amount > 0) {
                awardPot(winners[i], amount);
            }
        }
        hand.pot = 0;
    }

    for (SidePot& side_pot : hand.side_pots) {
        if (side_pot.amount == 0) continue;
        std::vector<Player*> eligible_winners;
        for (Player* winner : winners) {
            if (!winner) continue;
            if (std::find(side_pot.eligible_players.begin(), side_pot.eligible_players.end(), winner) != side_pot.eligible_players.end()) {
                eligible_winners.push_back(winner);
            }
        }
        const std::vector<Player*>& recipients = eligible_winners.empty() ? side_pot.eligible_players : eligible_winners;
        if (recipients.empty()) continue;
        int share = side_pot.amount / static_cast<int>(recipients.size());
        int remainder = side_pot.amount % static_cast<int>(recipients.size());
        for (size_t i = 0; i < recipients.size(); ++i) {
            int amount = share + (i < static_cast<size_t>(remainder) ? 1 : 0);
            if (amount > 0) {
                awardPot(recipients[i], amount);
            }
        }
        side_pot.amount = 0;
    }
    hand.side_pots.erase(std::remove_if(hand.side_pots.begin(), hand.side_pots.end(),
        [](const SidePot& sp) { return sp.amount == 0; }), hand.side_pots.end());
}

void awardPot(Player* player, int amount) {
    if (player && amount > 0) {
        player->stack += amount;
    }
}

} // namespace pot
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

    // Collect non-folded players with their bets
    struct PlayerBet {
        Player* player;
        int bet;
    };
    std::vector<PlayerBet> active_players;
    for (size_t i = 0; i < hand.players.size(); ++i) {
        if (i < hand.folded.size() && hand.folded[i]) continue;
        if (!hand.players[i]) continue;
        int bet = (i < hand.player_bets.size()) ? hand.player_bets[i] : 0;
        active_players.push_back({hand.players[i], bet});
    }

    if (active_players.empty()) {
        hand.pot = std::max(0, hand.pot);
        return;
    }

    // Sort by bet ascending to calculate side pots
    std::vector<size_t> indices(active_players.size());
    for (size_t i = 0; i < active_players.size(); ++i) {
        indices[i] = i;
    }
    std::sort(indices.begin(), indices.end(),
        [&active_players](size_t a, size_t b) { return active_players[a].bet < active_players[b].bet; });

    // Calculate side pots based on unique bet amounts
    int previous_bet = 0;
    int uncalled = 0;
    for (size_t i = 0; i < indices.size(); ++i) {
        size_t idx = indices[i];
        int current_bet = active_players[idx].bet;

        if (i > 0 && current_bet == previous_bet) {
            continue; // skip duplicate bet amounts
        }

        // Players from i to end have bet >= current_bet
        // Number of players who can contribute to this side pot
        size_t num_eligible = indices.size() - i;

        if (i > 0) {
            // Side pot amount: (current_bet - previous_bet) * num_eligible
            int side_pot_amount = (current_bet - previous_bet) * static_cast<int>(num_eligible);
            SidePot side_pot;
            side_pot.amount = side_pot_amount;

            // Eligible players are those with bet >= current_bet
            for (size_t j = i; j < indices.size(); ++j) {
                size_t orig_idx = indices[j];
                if (orig_idx < active_players.size()) {
                    side_pot.eligible_players.push_back(active_players[orig_idx].player);
                }
            }

            hand.side_pots.push_back(side_pot);
            uncalled += side_pot_amount;
        }

        previous_bet = current_bet;
    }

    // Main pot: subtract the total uncalled excess from the total pot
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
        // Collect winner indices and their seat positions for button-order odd-chip distribution
        // Seat 0 = dealer (button), Seat 1 = small blind, etc.
        // Earlier position = lower seat number = wins odd chips first
        std::vector<std::pair<int, size_t>> winner_seat_indices; // (seat, index in winners)
        for (size_t i = 0; i < winners.size(); ++i) {
            if (!winners[i]) continue;
            int seat = -1;
            for (const auto& player : hand.players) {
                if (player && player->id == winners[i]->id) {
                    seat = player->seat;
                    break;
                }
            }
            winner_seat_indices.emplace_back(seat, i);
        }
        // Sort by seat position (ascending = earlier position = button order)
        // Use manual selection sort to avoid std::sort const-correctness issues
        for (size_t i = 0; i + 1 < winner_seat_indices.size(); ++i) {
            size_t min_idx = i;
            for (size_t j = i + 1; j < winner_seat_indices.size(); ++j) {
                if (winner_seat_indices[j].first < winner_seat_indices[min_idx].first) {
                    min_idx = j;
                }
            }
            if (min_idx != i) {
                std::swap(winner_seat_indices[i], winner_seat_indices[min_idx]);
            }
        }

        // Distribute main pot following button order for odd chips
        size_t winner_idx = 0;
        for (size_t i = 0; i < winners.size(); ++i) {
            if (!winners[i]) continue;
            // Find this winner in the sorted-by-seat order
            while (winner_idx < winner_seat_indices.size() && winner_seat_indices[winner_idx].second != i) {
                ++winner_idx;
            }
            if (winner_idx < winner_seat_indices.size()) {
                int amount = share + (static_cast<int>(winner_idx) < remainder ? 1 : 0);
                if (amount > 0) {
                    awardPot(winners[i], amount);
                }
                ++winner_idx;
            }
        }
        hand.pot = 0;
    }

    // Distribute side pots - odd chips go to earliest position (lowest seat number)
    for (auto& side_pot : hand.side_pots) {
        if (side_pot.amount == 0) continue;
        // Copy eligible players and sort by seat (ascending = button order)
        std::vector<Player*> sorted_recipients;
        for (Player* p : side_pot.eligible_players) {
            sorted_recipients.push_back(p);
        }
        // Manual selection sort by seat (ascending)
        for (size_t i = 0; i + 1 < sorted_recipients.size(); ++i) {
            size_t min_idx = i;
            for (size_t j = i + 1; j < sorted_recipients.size(); ++j) {
                if (sorted_recipients[j]->seat < sorted_recipients[min_idx]->seat) {
                    min_idx = j;
                }
            }
            if (min_idx != i) {
                std::swap(sorted_recipients[i], sorted_recipients[min_idx]);
            }
        }
        int share = side_pot.amount / static_cast<int>(sorted_recipients.size());
        int rem = side_pot.amount % static_cast<int>(sorted_recipients.size());
        size_t r_idx = 0;
        for (Player* recipient : sorted_recipients) {
            int amount = share + (static_cast<int>(r_idx) < rem ? 1 : 0);
            if (amount > 0) {
                awardPot(recipient, amount);
            }
            ++r_idx;
        }
        side_pot.amount = 0;
    }
    // Remove zero-amount side pots
    hand.side_pots.erase(std::remove_if(hand.side_pots.begin(), hand.side_pots.end(),
        [](const SidePot& sp) { return sp.amount == 0; }),
        hand.side_pots.end());
}

void awardPot(Player* player, int amount) {
    if (player && amount > 0) {
        player->stack += amount;
    }
}

} // namespace pot
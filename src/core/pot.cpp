#include "pot.hpp"
#include "hand.hpp"
#include "models/player.hpp"
#include "models/table.hpp"
#include "models/hand.hpp"
#include "../common/constants.hpp"
#include "../common/logging.hpp"
#include <algorithm>
#include <limits>
#include <vector>

namespace pot {

int totalPotAmount(const Hand& hand) {
    int total = std::max(0, hand.pot);
    for (const SidePot& side_pot : hand.side_pots) {
        if (side_pot.amount > 0) {
            total += side_pot.amount;
        }
    }
    return total;
}

int buttonOrderPosition(const Hand& hand, int seat) {
    constexpr int num_seats = common::constants::NUM_SEATS;
    if (hand.table != nullptr && seat >= 0 && seat < num_seats) {
        const int dealer = hand.table->dealer_button_position;
        if (dealer >= 0 && dealer < num_seats) {
            return (seat - dealer + num_seats) % num_seats;
        }
    }
    return seat;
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

void distributePot(Hand& hand, const std::vector<Player*>& winners) {
    // Collect non-null winners with their seat positions for button-order
    // odd-chip distribution. The dealer button seat is the earliest
    // position (button order), followed by the remaining seat.
    std::vector<std::pair<int, Player*>> sorted_winners;
    for (Player* winner : winners) {
        if (!winner) continue;
        int seat = -1;
        for (const auto& player : hand.players) {
            if (player && player->id == winner->id) {
                seat = player->seat;
                break;
            }
        }
        sorted_winners.emplace_back(seat, winner);
    }
    std::sort(sorted_winners.begin(), sorted_winners.end(),
        [&hand](const auto& a, const auto& b) {
            return buttonOrderPosition(hand, a.first) <
                   buttonOrderPosition(hand, b.first);
        });

    if (!sorted_winners.empty() && hand.pot > 0) {
        int share = hand.pot / static_cast<int>(sorted_winners.size());
        int remainder = hand.pot % static_cast<int>(sorted_winners.size());
        // Distribute odd chips (remainder) to the earliest positions first.
        for (size_t i = 0; i < sorted_winners.size(); ++i) {
            int amount = share + (static_cast<int>(i) < remainder ? 1 : 0);
            if (amount > 0) {
                awardPot(sorted_winners[i].second, amount);
            }
        }
        hand.pot = 0;
    }

    // Distribute side pots to the best eligible hand(s); odd chips go to the
    // earliest position in button order.
    for (auto& side_pot : hand.side_pots) {
        if (side_pot.amount <= 0) continue;
        std::vector<Player*> eligible;
        for (Player* p : side_pot.eligible_players) {
            if (p) eligible.push_back(p);
        }
        std::vector<Player*> sorted_recipients =
            poker::determineWinnersAmong(hand, eligible);
        if (sorted_recipients.empty()) {
            common::log::log(common::log::Level::WARN,
                "distributePot: side pot with no eligible recipients; chips left unawarded");
            side_pot.amount = 0;
            continue;
        }
        std::sort(sorted_recipients.begin(), sorted_recipients.end(),
            [&hand](const Player* a, const Player* b) {
                return buttonOrderPosition(hand, a->seat) <
                       buttonOrderPosition(hand, b->seat);
            });
        int share = side_pot.amount / static_cast<int>(sorted_recipients.size());
        int rem = side_pot.amount % static_cast<int>(sorted_recipients.size());
        for (size_t r_idx = 0; r_idx < sorted_recipients.size(); ++r_idx) {
            int amount = share + (static_cast<int>(r_idx) < rem ? 1 : 0);
            if (amount > 0) {
                awardPot(sorted_recipients[r_idx], amount);
            }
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
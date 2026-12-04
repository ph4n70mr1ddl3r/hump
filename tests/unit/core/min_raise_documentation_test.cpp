#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"

/**
 * Documentation test for min_raise calculation after a raise.
 * 
 * Per NLHE rules, after a raise, the minimum re-raise (min_raise) must be:
 * min_raise = new_total_bet + (new_total_bet - previous_max_bet)
 * 
 * For example, after the blinds are posted (small blind 2, big blind 4):
 * - Player 1 (small blind) raises by 6, making total bet 8 (2 + 6)
 * - Previous max bet was 4 (big blind)
 * - Correct min_raise = 8 + (8 - 4) = 12
 * - This means a re-raise must be at least 12 total bet (adding 8 more chips:
 *   4 to call the current bet + 4 as the minimum raise size)
 * 
 * Bug: prior to fix, min_raise was set to just the raise amount (6) or just
 * the new total bet (8), which would incorrectly allow re-raises below the
 * proper NLHE minimum.
 */
TEST(MinRaiseDocumentation, RaiseSetsMinRaiseCorrectlyHeadsUp) {
    Player p1{"p1", "Player1", 100, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 100, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // After startHand: player_bets = {2, 4}, min_raise = 4, pot = 6

    // Player 1 (small blind) raises to total bet of 8 (amount = 6 additional)
    bool applied = poker::applyAction(hand, &p1, "raise", 6);
    EXPECT_TRUE(applied);

    // Correct min_raise = 12: new_total_bet(8) + raise_size(8-4) = 12
    // Buggy code would set min_raise = amount = 6, or min_raise = new_total_bet = 8
    EXPECT_EQ(hand.min_raise, 12)
        << "min_raise should be 12 after raise to 8, documenting correct NLHE rule";
}

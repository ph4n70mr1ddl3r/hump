#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/deck.hpp"
#include "server/player_action.hpp"

/**
 * Test: min_raise calculation after a raise with all players involved.
 * 
 * Per NLHE rules, after a raise, the minimum re-raise (min_raise) must be:
 * min_raise = new_total_bet + (new_total_bet - previous_max_bet)
 * 
 * This test verifies the correct min_raise calculation in a heads-up scenario
 * where the small blind raises after the big blind.
 */
TEST(NewMinRaiseTest, RaiseSetsMinRaiseCorrectlyHeadsUp) {
    // Create two players
    Player p1{"p1", "Player1", 100, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 100, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    // Create deck and hand, start hand with blinds
    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // After startHand: small blind (p1) posted 2, big blind (p2) posted 4
    // player_bets = {2, 4}, min_raise = 4, current_bet = 4, pot = 6
    // p1.stack = 98, p2.stack = 96

    // Player 1 (small blind) raises to total bet of 8 (amount = 6 additional)
    // Current max bet is 4 (big blind), player 1's current bet is 2
    // Correct min_raise after raise to 8 should be: 8 + (8 - 4) = 12
    // This means a re-raise must be at least 12 total bet (adding 8 more chips:
    //   4 to call the current bet + 4 as the minimum raise size)

    bool applied = poker::applyAction(hand, &p1, "raise", 6);
    EXPECT_TRUE(applied);

    // Correct min_raise = 12: new_total_bet(8) + raise_size(8-4) = 12
    EXPECT_EQ(hand.min_raise, 12)
        << "min_raise should be 12 after raise to 8 per NLHE rule";
}

/**
 * Test: min_raise enforcement for re-raise validation.
 * After a raise to 8, a re-raise to 6 should be invalid (below min_raise=12),
 * and a re-raise to 12 should be valid (at min_raise).
 */
TEST(NewMinRaiseTest, MinRaiseEnforcesMinimumReRaise) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Player 1 (small blind) raises by 6 (total contribution = 8)
    poker::applyAction(hand, &p1, "raise", 6);

    // After the raise, min_raise should be 12
    // A re-raise to 6 should be INVALID (below min_raise)
    // A re-raise to 12 should be VALID (at min_raise)

    // Player 2 (big blind) tries to re-raise to 6 - should fail
    bool result = player_action::validateAction(hand, p2, "raise", 6);
    EXPECT_FALSE(result) << "Re-raise to 6 should be invalid when min_raise = 12";

    // Player 2 tries to re-raise to 12 - should succeed
    result = player_action::validateAction(hand, p2, "raise", 12);
    EXPECT_TRUE(result) << "Re-raise to 12 should be valid when min_raise = 12";
}

/**
 * Test: check is valid when player already has highest bet.
 * This documents the fix for the validateAction check bug.
 */
TEST(NewCheckTest, CheckValidWhenPlayerHasHighestBet) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // After startHand: player_bets = {2, 4}
    // Now set player_bets to simulate Player2 having bet more
    hand.player_bets[0] = 4; // Player1 bet 4
    hand.player_bets[1] = 6; // Player2 bet 6 (more than Player1)
    hand.folded = {false, false};
    hand.current_player_to_act = &p2; // It's Player2's turn

    // Player2 should be able to check (amount=0) since they already have the highest bet
    bool result = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_TRUE(result) << "Player should be able to check when they already have the highest bet";
}

/**
 * Test: call with correct amount when facing a bet.
 */
TEST(NewCallTest, CallWithCorrectAmountWhenFacingBet) {
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // player_bets = {4, 2}
    hand.player_bets[0] = 4;
    hand.player_bets[1] = 2;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2; // It's Player2's turn

    // Player2 must call exactly 2 to match Player1's bet
    bool result = player_action::validateAction(hand, p2, "call", 2);
    EXPECT_TRUE(result) << "Player should be able to call the required amount";

    // Calling with 0 should fail (player is facing a bet)
    bool result_zero = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_FALSE(result_zero) << "Player should NOT be able to check when facing a bet";
}

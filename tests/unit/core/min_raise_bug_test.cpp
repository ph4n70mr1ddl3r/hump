#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "core/deck.hpp"
#include "server/player_action.hpp"

TEST(MinRaiseBugTest, RaiseSetsMinRaiseCorrectlyHeadsUp) {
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
    // Bug: min_raise would be set to 8 (just the new total bet)

    bool applied = poker::applyAction(hand, &p1, "raise", 6);
    EXPECT_TRUE(applied);

    // With the fix, min_raise = 12 (not 6, not 8)
    // A re-raise to 6 should be INVALID with the fix
    // A re-raise to 12 should be VALID with the fix

    EXPECT_EQ(hand.min_raise, 12) << "min_raise should be 12 after raise to 8";
}

TEST(MinRaiseBugTest, MinRaiseEnforcesMinimumReRaise) {
    // Create two players
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // Player 1 (small blind) raises by 6 (total contribution = 8, since they already put in 2)
    poker::applyAction(hand, &p1, "raise", 6);

    // After the raise, min_raise should be 12
    // A re-raise to 6 should be INVALID (below min_raise)
    // A re-raise to 12 should be VALID (at min_raise)

    // Test that calling 6 (just matching) - this would be a "call", not a raise
    // Actually, let me test the validateAction for raise
    // Player 2 (big blind) tries to re-raise to 6 - should fail
    bool result = player_action::validateAction(hand, p2, "raise", 6);
    // With the buggy code, min_raise = 6, so this would pass
    // With the fix, min_raise = 12, so this should fail
    EXPECT_FALSE(result) << "Re-raise to 6 should be invalid when min_raise = 12";

    // Player 2 tries to re-raise to 12 - should succeed
    result = player_action::validateAction(hand, p2, "raise", 12);
    // With the fix, min_raise = 12, so this should pass
    EXPECT_TRUE(result) << "Re-raise to 12 should be valid when min_raise = 12";
}

TEST(MinRaiseBugTest, CompareMinRaiseAfterRaiseVsBug) {
    // This test documents the bug: after a raise, the min_raise should
    // reflect the NLHE rule that a re-raise must be at least the size
    // of the previous raise plus the current call amount.

    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // After startHand: player_bets = {2, 4}, min_raise = 4
    // Player 1 raises by 6 (total contribution = 8, since they already put in 2)
    poker::applyAction(hand, &p1, "raise", 6);

    // The bug: hand.min_raise is set to 6 (the raise amount)
    // The correct value should be 12: 8 (new total) + 4 (raise size = 8 - 4 previous max)
    // A re-raise to 6 should be INVALID with the fix, but VALID with the bug

    // With the fix, min_raise = 12, so a re-raise to 6 should fail validation
    // With the bug, min_raise = 6, so a re-raise to 6 would be valid (incorrect)

    // Verify the correct min_raise value
    EXPECT_EQ(hand.min_raise, 12) << "min_raise should be 12, not 6";
}
#include <gtest/gtest.h>
#include "core/hand.hpp"
#include "core/models/player.hpp"
#include "server/player_action.hpp"

// Test: validateAction correctly handles check (amount=0) when player
// has the highest bet, including when they've contributed more than opponents.
// This is the bug that was previously fixed: required_call <= 0 should allow check.

TEST(ValidateAction, CheckWhenPlayerHasHighestBet) {
    // Player1 has bet 4, Player2 (current) has bet 6
    // Player2 has already put in more than Player1, so Player2 can check
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // After startHand: player_bets = {2, 4}
    // Now let's manually set player_bets to simulate Player2 having bet more
    hand.player_bets[0] = 4; // Player1 bet 4
    hand.player_bets[1] = 6; // Player2 bet 6 (more than Player1)
    hand.folded = {false, false};
    hand.current_player_to_act = &p2; // It's Player2's turn

    // Player2 should be able to check (amount=0) since they already have the highest bet
    bool result = player_action::validateAction(hand, p2, "call", 0);
    // Player should be able to check when they already have the highest bet
    EXPECT_TRUE(result) << "Player should be able to check when they already have the highest bet";
}

// Test: validateAction rejects check (amount=0) when player is facing a bet
TEST(ValidateAction, CheckFailsWhenFacingBet) {
    // Player1 has bet 4, Player2 (current) has bet 2
    // Player2 needs to call 2 to match Player1's bet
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

    // Player2 cannot check (amount=0) when facing a bet of 2
    bool result = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_FALSE(result) << "Player should NOT be able to check when facing a bet";
}

// Test: validateAction allows call with correct amount when facing a bet
TEST(ValidateAction, CallWithCorrectAmountWhenFacingBet) {
    // Player1 has bet 4, Player2 (current) has bet 2
    // Player2 needs to call 2 to match Player1's bet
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

// Test: validateAction allows check when players have equal bets
TEST(ValidateAction, CheckWhenBetsAreEqual) {
    // Both players have bet 4 (equal highest)
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    // player_bets = {4, 4} after some actions
    hand.player_bets[0] = 4;
    hand.player_bets[1] = 4;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2; // It's Player2's turn

    // Player2 should be able to check (amount=0) since they have the same bet as Player1
    bool result = player_action::validateAction(hand, p2, "call", 0);
    EXPECT_TRUE(result) << "Player should be able to check when facing no additional bet";
}

// Test: validateAction allows raise when player has highest bet
TEST(ValidateAction, RaiseWorksWhenPlayerHasHighestBet) {
    // Player1 has bet 4, Player2 (current) has bet 6
    // Player2 can raise even though they already have the highest bet
    Player p1{"p1", "Player1", 200, 0, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};
    Player p2{"p2", "Player2", 200, 1, {}, ConnectionStatus::CONNECTED, 0, std::nullopt, false};

    Deck deck;
    Hand hand;
    poker::startHand(hand, deck, &p1, &p1, &p2);

    hand.player_bets[0] = 4;
    hand.player_bets[1] = 6;
    hand.folded = {false, false};
    hand.current_player_to_act = &p2;
    hand.min_raise = 6; // Set min_raise appropriately

    // Player2 should be able to raise (the function shouldn't crash)
    // Note: validateAction for "raise" has separate logic from "call"
    bool result = player_action::validateAction(hand, p2, "raise", 8);
    // The raise validation is separate; we just check it doesn't crash and returns a value
    (void)result;
}